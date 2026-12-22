import argparse
import json
import subprocess
import tempfile
from pathlib import Path
from zipfile import ZipFile


parser = argparse.ArgumentParser()
parser.add_argument("package", type=Path)
parser.add_argument("--image", default="sevenbridge:inventory")
parser.add_argument("--output", type=Path)
parser.add_argument("--baseline", type=Path)
parser.add_argument("--strict", action="store_true", help="Fail on any observed metadata or deprecation difference")
args = parser.parse_args()
tools = Path(__file__).resolve().parent


def php(image, *options, allow_missing=False):
    command = [
        "docker", "run", "--rm", "--network", "none", "-v", f"{tools}:/tools:ro",
        "-v", f"{work}:/work:ro", "-v", f"{tools.parent / 'tests'}:/tests:ro", image, "php", *options,
    ]
    result = subprocess.run(command, stdout=subprocess.PIPE, timeout=150)
    if result.returncode and not (allow_missing and result.returncode == 1):
        raise RuntimeError(result.stdout.decode("utf-8", errors="replace")[:500])
    return result.stdout


def counts(items):
    return {name: len(values) for name, values in items.items()}


def different_cases(expected, observed):
    return sorted(name for name in expected.keys() | observed.keys() if expected.get(name) != observed.get(name))


def diagnostic_counts(sample):
    messages = sample["deprecations"] or {}
    return sum(map(len, messages.values()))


def compare_behavior(image, version, options, fixture):
    script = ["/tests/parity.php", "--record", "--drivers", "--require-mbstring"]
    reference = json.loads(php(image, *script))
    if reference["php"] != fixture["references"][version]:
        raise RuntimeError(f"PHP {version} reference changed")
    expected = {**fixture["cases"], **fixture["versions"][version]}
    extra = sorted(reference["cases"].keys() - expected.keys())
    if not expected or not extra:
        raise RuntimeError(f"Missing common or driver checks for PHP {version}")
    drift = [k for k, v in expected.items() if reference["cases"].get(k) != v]
    if drift:
        raise RuntimeError(f"PHP {version} fixture differs from live reference: {drift[:8]}")
    actual = json.loads(php(args.image, *options, "-d", f"sevenbridge.php7_version={version}", *script))
    if actual["php"] != target["php"]:
        raise RuntimeError("Target runtime changed between inventory and behavior checks")
    delta = different_cases(reference["cases"], actual["cases"])
    notices = different_cases(reference["deprecations"] or {}, actual["deprecations"] or {})
    for key in delta[:8]:
        print(version, key, "expected", reference["cases"].get(key), "got", actual["cases"].get(key))
    return {"profile": version, "cases": len(reference["cases"]), "additional_cases": extra, "differences": delta,
            "cases_with_different_deprecations": len(notices), "deprecation_differences": notices,
            "matching_cases_including_deprecations": len(reference["cases"].keys() - set(delta) - set(notices)),
            "reference_deprecations": diagnostic_counts(reference),
            "target_deprecations": diagnostic_counts(actual)}


with tempfile.TemporaryDirectory() as directory:
    work = Path(directory)
    with ZipFile(args.package) as archive:
        (work / "sevenbridge.so").write_bytes(archive.read(f"{args.package.stem}/sevenbridge.so"))
        for name in ("parity.php", "scoped.php", "php7.json"):
            packaged = archive.read(f"{args.package.stem}/tests/{name}")
            if packaged.replace(b"\r\n", b"\n") != (tools.parent / "tests" / name).read_bytes().replace(b"\r\n", b"\n"):
                raise RuntimeError(f"Package contains a different tests/{name}")
    options = ["-d", "extension=/work/sevenbridge.so"]
    version = php(args.image, *options, "-r", "echo phpversion('sevenbridge');").decode()
    target = json.loads(php(args.image, *options, "/tools/inventory.php"))
    if "sevenbridge" not in target["extensions"]:
        raise RuntimeError("SevenBridge did not load")
    suites = ["surface", "arguments", "constants"]
    checks = {suite: php(args.image, *options, f"/tests/{suite}.php").decode().strip() for suite in suites}
    report = {"target": target["php"], "sevenbridge": version, "target_checks": checks,
              "target_extensions": sorted(target["extensions"]), "comparisons": []}
    fixture = json.loads((tools.parent / "tests" / "php7.json").read_bytes())
    report["common_cases"] = sorted(fixture["cases"])
    failed = False
    if args.baseline:
        previous = json.loads(args.baseline.read_bytes())
        reviewed = {row["reference"]: row for row in previous["comparisons"]}
        removed = sorted(set(previous["common_cases"]) - fixture["cases"].keys())
        if removed:
            report["dropped_common_cases"] = removed
            print("Removed common cases", removed[:8])
            failed = True
    for minor in range(5):
        image = f"php:7.{minor}-cli"
        raw = php(image, "/tools/inventory.php")
        source = json.loads(raw)
        if not source["php"].startswith(f"7.{minor}.") or not all(source["api"].values()):
            raise RuntimeError(f"Invalid reference from {image}")
        (work / "reference.json").write_bytes(raw)
        compare = ["/tools/inventory.php", "/work/reference.json"]
        baseline = json.loads(php(args.image, *compare, allow_missing=True))
        profile = f"7.{minor}"
        result = json.loads(php(args.image, *options, "-d", f"sevenbridge.php7_version={profile}", *compare, allow_missing=True))
        behavior = compare_behavior(image, profile, options, fixture)
        if behavior["differences"]:
            failed = True
        restored = {key: sorted(set(names) - set(result["missing"][key]))
                    for key, names in baseline["missing"].items()}
        changed = set().union(*result["changed"].values())
        differences = sorted(changed.intersection(set().union(*restored.values())))
        if result["extensions_absent"] or any(result["missing"].values()) or differences or result["changed"]["class_kinds"]:
            failed = True
        record = {"reference": source["php"], "extensions": sorted(source["extensions"]),
                  "reference_counts": counts(source["api"]), "restored": restored,
                  "extensions_absent": result["extensions_absent"], "missing": result["missing"],
                  "changed_counts": counts(result["changed"]), "changed": result["changed"],
                  "restored_with_differences": differences, "behavior": behavior,
                  "callable_but_deprecated": result["callable_but_deprecated"]}
        record["checks"] = {suite: php(image, f"/tests/{suite}.php").decode().strip()
                            for suite in (suites if minor == 0 else ["constants"])}
        record["strict_match"] = not (result["extensions_absent"] or any(result["missing"].values())
                                      or any(result["changed"].values()) or behavior["differences"]
                                      or behavior["deprecation_differences"])
        if args.strict and not record["strict_match"]:
            failed = True
        if args.baseline:
            prior = reviewed[record["reference"]]
            regressions = {k: sorted(set(names) - set(prior["changed"][k])) for k, names in record["changed"].items()}
            dropped = set(prior["behavior"]["additional_cases"]) - set(behavior["additional_cases"])
            new_notices = set(behavior["deprecation_differences"]) - set(prior["behavior"]["deprecation_differences"])
            if (any(regressions.values()) or dropped or new_notices or behavior["cases"] < prior["behavior"]["cases"]
                    or record["reference_counts"] != prior["reference_counts"]):
                record["new_metadata_differences"] = regressions
                record["dropped_cases"] = sorted(dropped)
                record["new_deprecation_differences"] = sorted(new_notices)
                print(profile, "comparison regression", regressions, sorted(dropped), sorted(new_notices))
                failed = True
        report["comparisons"].append(record)
        print(record["reference"], counts(record["missing"]), record["changed_counts"],
              behavior["cases"], "behavior cases,", len(behavior["differences"]), "differences excluding E_DEPRECATED,",
              behavior["cases_with_different_deprecations"], "cases with different E_DEPRECATED events")
    report["strict_match"] = all(row["strict_match"] for row in report["comparisons"])
    if args.output:
        args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    if failed:
        raise SystemExit("PHP 7 comparison failed. Check API coverage, metadata, behavior and deprecations.")
