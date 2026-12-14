#include "stm32f10x.h"
#include "Delay.h"
#include "OLED.h"
#include "HC12.h"
#include "MAVLink.h"
#include "MAVLinkTx.h"
#include "MissionConfig.h"
#include "NRF24.h"
#include "PWM.h"
#include "Tick.h"
#include "UART4.h"
#include "UART5.h"
#include <math.h>

#define OFFBOARD (6UL << 16)
#define AUTO_LAND ((6UL << 24) | (4UL << 16))
#define SETPOINT_PERIOD 100UL
#define ARRIVAL_RADIUS 0.18f
#define SENSOR_JUMP_RADIUS 0.55f

/* Values 0-11 are the ground station's existing phase numbers. */
enum Phase {
    IDLE, TAKEOFF, TO_PICKUP, WAIT_DROP, TO_DROP, DROP, RETURN_PICKUP,
    WAIT_LAND, TO_LAND, LAND, COMPLETE, FAILED, PREPARE
};

typedef struct { float x, y, z; } Point;

static const Point field_targets[] = {
    {0, 0, 0}, {2.0f, 1.0f, 0}, {3.25f, 1.0f, 0},
    {3.25f, -1.0f, 0}, {2.0f, -1.0f, 0}
};
static const Point pickup = {1.0f, 0, 0};
static Point home, goal, command;
static float axis_cos, axis_sin;

static Point field_goal(Point field)
{
    Point result;
    result.x = home.x + axis_cos * field.x - axis_sin * field.y;
    result.y = home.y + axis_sin * field.x + axis_cos * field.y;
    result.z = home.z - FLIGHT_HEIGHT_M;
    return result;
}

static float distance_squared(Point a, Point b)
{
    float dx = a.x - b.x;
    float dy = a.y - b.y;
    float dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}

static float step_towards(float current, float target, float limit)
{
    if (target > current + limit) return current + limit;
    if (target < current - limit) return current - limit;
    return target;
}

static unsigned char receive_target(void)
{
    unsigned char data;
    if (!NRF24_DataReady()) return 0;
    data = NRF24_ReadPayload();
    return data >= 'A' && data <= 'D' ? (unsigned char)(data - 'A' + 1) : 0;
}

static void init_key(void)
{
    GPIO_InitTypeDef gpio;
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOC, ENABLE);
    GPIO_StructInit(&gpio);
    gpio.GPIO_Pin = GPIO_Pin_0;
    gpio.GPIO_Mode = GPIO_Mode_IPD;
    GPIO_Init(GPIOC, &gpio);
}

int main(void)
{
    enum Phase phase = IDLE, previous;
    Point actual, last_position = {0, 0, 0}, origin = {0, 0, 0};
    unsigned long now, entered, last_tx, last_status, last_request, last_mode;
    unsigned long last_position_sequence = 0, last_radio, near_since, key_since;
    unsigned char target = 0, radio, events = 0, seq = 0, near = 0;
    unsigned char fresh, armed, offboard, sample, jumped, handoff = 0;
    unsigned char key_released = 0, key_held = 0, drop_broadcast_ended = 0;
    float angle = FIELD_YAW_DEG * 0.01745329252f;
    float field_x, field_y;
    unsigned long elapsed;

    OLED_Init();
    Tick_Init();
    init_key();
    UART4_Init();
    UART5_Init();
    MAVLink_Init();
    MAVLinkTx_Init();
    NRF24_Init();
    NRF24_RxMode();
    axis_cos = cosf(angle);
    axis_sin = sinf(angle);
    if (MISSION_ENABLED) PWM_Init();
    OLED_ShowString(1, 1, MISSION_ENABLED ? "MISSION" : "MISSION LOCKED");
    OLED_ShowString(2, 1, "PHASE");
    OLED_ShowString(3, 1, "TARGET");
    entered = last_tx = last_status = last_request = last_mode = Tick_Ms();
    last_radio = near_since = key_since = entered;

    for (;;)
    {
        MAVLink_Update();
        now = Tick_Ms();
        previous = phase;
        elapsed = now - entered;
        fresh = MAVLink_HeartbeatFresh(now) && MAVLink_PositionFresh(now);
        armed = MAVLink_IsArmed();
        offboard = MAVLink_GetMode() == OFFBOARD;
        actual.x = MAVLink_GetX();
        actual.y = MAVLink_GetY();
        actual.z = MAVLink_GetZ();
        fresh = fresh && fabsf(actual.x) < 1000.0f &&
                fabsf(actual.y) < 1000.0f && fabsf(actual.z) < 1000.0f;
        sample = MAVLink_PositionSequence() != last_position_sequence;
        jumped = sample && last_position_sequence != 0 &&
                 distance_squared(last_position, actual) >
                     SENSOR_JUMP_RADIUS * SENSOR_JUMP_RADIUS;
        if (sample)
        {
            last_position_sequence = MAVLink_PositionSequence();
            last_position = actual;
        }
        radio = receive_target();

        if (MISSION_ENABLED && phase == IDLE)
        {
            if (MAVLink_HeartbeatFresh(now) && !armed && now - last_request >= 1500UL)
            {
                last_request = now;
                MAVLinkTx_CommandLong(511, 32, 50000);
                MAVLinkTx_CommandLong(511, 245, 500000);
                MAVLinkTx_CommandLong(511, 132, 200000);
            }
            if (!GPIO_ReadInputDataBit(GPIOC, GPIO_Pin_0))
            {
                key_released = 1;
                key_held = 0;
            }
            else if (key_released && !key_held)
            {
                key_since = now;
                key_held = 1;
            }
            if (key_held && now - key_since >= 800UL && fresh && !armed &&
                !offboard && MAVLink_OnGround(now) && MAVLink_RangeValid(now))
            {
                home = goal = command = actual;
                phase = PREPARE;
            }
        }
        else if (phase == PREPARE)
        {
            if (!fresh || !MAVLink_RangeValid(now) || jumped || elapsed >= 20000UL ||
                distance_squared(home, actual) > 0.25f * 0.25f)
                phase = FAILED;
            else if (armed && offboard && elapsed >= 1500UL && MAVLink_OnGround(now))
            {
                goal = field_goal(field_targets[0]);
                phase = TAKEOFF;
            }
        }
        else if (phase >= TAKEOFF && phase <= TO_LAND)
        {
            origin.x = actual.x - home.x;
            origin.y = actual.y - home.y;
            origin.z = actual.z - home.z;
            field_x = axis_cos * origin.x + axis_sin * origin.y;
            field_y = -axis_sin * origin.x + axis_cos * origin.y;
            if (!fresh || !MAVLink_RangeValid(now) || jumped || !armed || !offboard ||
                elapsed >= 22000UL || MAVLink_RangeCm() > (FLIGHT_HEIGHT_M + 0.45f) * 100.0f ||
                field_x < -0.7f || field_x > 3.9f || fabsf(field_y) > 1.7f ||
                origin.z < -FLIGHT_HEIGHT_M - 0.45f || origin.z > 0.45f)
                phase = FAILED;
            else
            {
                if (distance_squared(actual, goal) > ARRIVAL_RADIUS * ARRIVAL_RADIUS)
                    near = 0;
                else if (sample && !near)
                {
                    near_since = now;
                    near = 1;
                }

                switch (phase)
                {
                case TAKEOFF:
                    if (near && now - near_since >= 400UL)
                    {
                        goal = field_goal(pickup);
                        phase = TO_PICKUP;
                    }
                    break;
                case TO_PICKUP:
                case RETURN_PICKUP:
                    if (near && now - near_since >= 400UL)
                    {
                        target = 0;
                        phase = phase == TO_PICKUP ? WAIT_DROP : WAIT_LAND;
                        NRF24_RxMode();
                        radio = 0;
                    }
                    break;
                case WAIT_DROP:
                case WAIT_LAND:
                    if (near && now - near_since >= 2000UL && radio &&
                        (phase == WAIT_DROP || drop_broadcast_ended))
                    {
                        target = radio;
                        goal = field_goal(field_targets[target]);
                        events |= phase == WAIT_DROP ? 0x04 : 0x08;
                        phase = phase == WAIT_DROP ? TO_DROP : TO_LAND;
                    }
                    break;
                case TO_DROP:
                    if (near && now - near_since >= 600UL)
                    {
                        PWM_Release();
                        phase = DROP;
                    }
                    break;
                case DROP:
                    if (!near) phase = FAILED;
                    else if (elapsed >= 1000UL)
                    {
                        PWM_Hold();
                        events |= 0x01;
                        goal = field_goal(pickup);
                        phase = RETURN_PICKUP;
                    }
                    break;
                case TO_LAND:
                    if (near && now - near_since >= 600UL)
                    {
                        phase = LAND;
                        MAVLinkTx_SetMode(AUTO_LAND);
                        last_mode = now;
                    }
                    break;
                default: break;
                }
            }
        }
        else if (phase == LAND)
        {
            if (!MAVLink_HeartbeatFresh(now) || elapsed >= 18000UL)
                phase = FAILED;
            else if (!armed)
            {
                if (handoff && MAVLink_OnGround(now))
                {
                    events |= 0x02;
                    phase = COMPLETE;
                }
                else if (!handoff) phase = FAILED;
            }
            else if (MAVLink_GetMode() == AUTO_LAND)
                handoff = 1;
            else if (handoff || !offboard || !fresh || jumped || elapsed >= 3000UL)
                phase = FAILED;
            else if (now - last_mode >= 400UL)
            {
                MAVLinkTx_SetMode(AUTO_LAND);
                last_mode = now;
            }
        }

        if (radio)
            last_radio = now;
        if ((phase == RETURN_PICKUP || phase == WAIT_LAND) && !radio &&
            now - last_radio >= 350UL)
            drop_broadcast_ended = 1;
        if (phase != previous)
        {
            if (previous == DROP && phase == FAILED) PWM_Hold();
            if (phase == RETURN_PICKUP) drop_broadcast_ended = 0;
            entered = now;
            near = 0;
        }

        if (now - last_tx >= SETPOINT_PERIOD &&
            (phase == PREPARE || (phase >= TAKEOFF && phase < LAND) ||
             (phase == LAND && !handoff && offboard)))
        {
            last_tx = now;
            command.x = step_towards(command.x, goal.x, 0.035f);
            command.y = step_towards(command.y, goal.y, 0.035f);
            command.z = step_towards(command.z, goal.z, 0.025f);
            MAVLinkTx_SetPosition(command.x, command.y, command.z);
        }

        if (now - last_status >= 200UL)
        {
            unsigned char shown = phase == PREPARE ? IDLE : phase;
            last_status = now;
            HC12_SendFrame((phase == IDLE || phase == PREPARE || !fresh) ? 0 :
                           (signed short)((home.z - actual.z) * 100.0f),
                           MAVLink_GetVoltMv(), 1, target, shown, events, fresh, seq++);
            events = 0;
            OLED_ShowNum(2, 7, (unsigned int)phase, 2);
            OLED_ShowChar(3, 9, target ? (char)('A' + target - 1) : '-');
        }
        Delay_ms(2);
    }
}
