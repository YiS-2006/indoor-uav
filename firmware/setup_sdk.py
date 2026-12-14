"""Populate local Keil dependencies from an STM32F10x SDK or the original project."""
import argparse
import shutil
from pathlib import Path, PureWindowsPath
from xml.etree import ElementTree


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Extracted SDK or original Keil project directory")
    source = parser.parse_args().source.resolve()
    if not source.is_dir():
        parser.error(f"Directory does not exist: {source}")

    firmware = Path(__file__).resolve().parent
    project = ElementTree.parse(firmware / "project.uvprojx")
    user_templates = {"stm32f10x_it.c", "stm32f10x_it.h", "stm32f10x_conf.h"}
    destinations = set()
    for entry in project.findall(".//Groups/Group/Files/File/FilePath"):
        relative = PureWindowsPath(entry.text)
        if relative.parts[0] in {"Start", "Library"} or relative.name in user_templates:
            destinations.add(relative)

    by_name = {}
    needed = {path.name.lower() for path in destinations}
    for file in source.rglob("*"):
        if file.name.lower() in needed and file.is_file():
            by_name.setdefault(file.name.lower(), []).append(file)

    planned = []
    issues = []
    for relative in sorted(destinations):
        exact = source.joinpath(*relative.parts)
        choices = by_name.get(relative.name.lower(), [])
        if exact.is_file():
            selected = exact
        elif not choices:
            issues.append(f"Missing: {relative.name}")
            continue
        elif len(choices) == 1 or all(
            path.read_bytes() == choices[0].read_bytes() for path in choices[1:]
        ):
            selected = choices[0]
        else:
            issues.append(f"Multiple different copies: {relative.name}")
            continue
        destination = firmware.joinpath(*relative.parts)
        if destination.exists() and destination.read_bytes() != selected.read_bytes():
            issues.append(f"Local copy already differs: {relative}")
            continue
        planned.append((selected, destination))

    if issues:
        parser.error("\n".join(issues) + "\nSupply one SDK version or the original Keil project.")

    for selected, destination in planned:
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(selected, destination)
    print(f"Ready: {len(planned)} local Keil dependency files")


if __name__ == "__main__":
    main()
