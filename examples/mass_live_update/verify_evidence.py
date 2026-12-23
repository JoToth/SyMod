#!/usr/bin/env python3
"""Check the recorded startup sequence and state observations from the demo."""
import csv
import itertools
import sys


def require(condition, message):
    if not condition:
        raise ValueError(message)


def read(path):
    with open(path, newline="", encoding="utf-8") as stream:
        return list(csv.DictReader(stream, delimiter="\t"))


def verify(state_path, start_path):
    states = read(state_path)
    starts = read(start_path)
    ordered = ["mass.A" + "".join("." + c for c in suffix)
               for depth in range(4) for suffix in itertools.product("ABC", repeat=depth)]
    expected = set(ordered)
    require(len(states) == len(expected) and {r["plugin_id"] for r in states} == expected,
            "state report does not contain exactly the expected tree")
    for row in states:
        node = row["plugin_id"]
        parent = node.rsplit(".", 1)[0] if node != "mass.A" else "-"
        require(row["parent"] == parent, f"{node}: incorrect parent")
        for field in ("release", "running", "schema", "count", "sum", "max"):
            require(row[f"before_{field}"] == row[f"after_{field}"],
                    f"{node}: {field} changed during rollback")
        require(row["after_release"] == "2" and row["after_running"] == "1"
                and row["after_schema"] == "2" and row["after_count"] == "2",
                f"{node}: not restored to running v2")
        require(row["resumed_schema"] == "2"
                and int(row["resumed_count"]) == int(row["after_count"]) + 1
                and int(row["resumed_sum"]) == int(row["after_sum"]) + 1
                and row["resumed_max"] == row["after_max"], f"{node}: resume mismatch")
    require(bool(starts), "no v3 startup events")
    seen = set()
    for i, row in enumerate(starts, 1):
        node = row["plugin_id"]
        require(row["sequence"] == str(i) and row["version"] == "3"
                and node in expected and node not in seen, "invalid startup event")
        seen.add(node)
        require(row["start_succeeded"] == ("0" if i == len(starts) else "1"),
                "unexpected startup result")
    require(starts[-1]["plugin_id"] == "mass.A.B.B.C", "wrong failing plugin")
    require([row["plugin_id"] for row in starts] ==
            ordered[:ordered.index("mass.A.B.B.C") + 1], "incomplete startup sequence")
    print(f"EVIDENCE PASS: {len(states)} restored nodes, {len(starts)} v3 starts, "
          f"failure={starts[-1]['plugin_id']}")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: verify_evidence.py state.evidence.tsv starts.tsv")
    try:
        verify(sys.argv[1], sys.argv[2])
    except (ValueError, KeyError, OSError) as exc:
        sys.exit(f"EVIDENCE FAIL: {exc}")
