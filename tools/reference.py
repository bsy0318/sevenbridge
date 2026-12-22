import json
import subprocess
from pathlib import Path


tests = Path(__file__).resolve().parents[1] / "tests"


def record(minor):
    command = [
        "docker", "run", "--rm", "--network", "none", "-v", f"{tests}:/tests:ro",
        f"php:{minor}-cli", "php", "/tests/parity.php", "--record",
    ]
    data = json.loads(subprocess.check_output(command, timeout=150))
    if not data["php"].startswith(minor + ".") or not data["cases"]:
        raise RuntimeError(f"Invalid reference for {minor}")
    return data


def main():
    fixture = {"references": {}, "cases": {}, "versions": {}}
    for n in range(5):
        version = f"7.{n}"
        data = record(version)
        if not n:
            fixture["cases"] = data["cases"]
        base = fixture["cases"]
        if list(base) != list(data["cases"]):
            raise RuntimeError(f"Case inventory changed in {version}")
        changes = {k: v for k, v in data["cases"].items() if base[k] != v}
        fixture["references"][version] = data["php"]
        fixture["versions"][version] = changes
        print(data["php"], len(base), "cases,", len(changes), "different from 7.0")
    (tests / "php7.json").write_text(json.dumps(fixture, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
