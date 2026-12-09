"""Read-only DDNet compatibility audit. Never relabels or downloads executable code."""
import argparse
import json
import re
from pathlib import Path
from urllib.request import Request, urlopen

ROOT = Path(__file__).resolve().parents[1]
FIELDS = ("DDNET_VERSION_NUMBER", "GAME_RELEASE_VERSION_INTERNAL", "GAME_NETVERSION", "GAME_NETVERSION7", "CLIENT_VERSION7")

def fields(text):
    result = {}
    for name in FIELDS:
        match = re.search(r"^#define\s+" + name + r"\s+(.+?)\s*$", text, re.MULTILINE)
        if not match:
            raise ValueError("Missing DDNet field: " + name)
        result[name] = match.group(1).strip().strip(chr(34))
    return result

def compare(local, upstream):
    protocol = all(local[k] == upstream[k] for k in ("GAME_NETVERSION", "GAME_NETVERSION7", "CLIENT_VERSION7"))
    return {"local": local, "upstream": upstream, "protocol_identifiers_match": protocol,
            "newer_upstream": int(upstream["DDNET_VERSION_NUMBER"]) > int(local["DDNET_VERSION_NUMBER"]),
            "official_client_attestation": False,
            "note": "Matching protocol identifiers do not prove full compatibility, official origin or permission on a server."}

def read_url(url):
    request = Request(url, headers={"User-Agent": "NullClient-compatibility-audit", "Accept": "application/vnd.github+json"})
    with urlopen(request, timeout=15) as response:
        return response.read(256_000).decode("utf-8")

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reference-file", type=Path, help="Offline upstream version.h fixture")
    parser.add_argument("--output", type=Path, help="Save refreshed JSON report")
    args = parser.parse_args()
    try:
        if args.reference_file:
            upstream = args.reference_file.read_text(encoding="utf-8")
            reference = "offline fixture"
        else:
            upstream = read_url("https://raw.githubusercontent.com/ddnet/ddnet/master/src/game/version.h")
            reference = "official master (development branch, not a stable release guarantee)"
        report = compare(fields((ROOT / "src/game/version.h").read_text(encoding="utf-8")), fields(upstream))
        report["reference"] = reference
        text = json.dumps(report, indent=2)
        print(text)
        if args.output:
            args.output.write_text(text + "\n", encoding="utf-8")
        return 0
    except (ValueError, KeyError, OSError) as error:
        print("Compatibility audit could not refresh: " + str(error))
        return 1

if __name__ == "__main__":
    raise SystemExit(main())
