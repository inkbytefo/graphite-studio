import json
from pathlib import Path
import subprocess
import sys
import tempfile


def call(binary, mode, workspace, requests):
    proc = subprocess.run([binary, mode, workspace], input="\n".join(map(json.dumps, requests))+"\n",
                          text=True, capture_output=True, check=True, timeout=20)
    return [json.loads(line) for line in proc.stdout.splitlines()]


def cli(tool, **args):
    return {"tool": tool, "arguments": args}


def mcp(id, method, **params):
    return {"jsonrpc": "2.0", "id": id, "method": method, "params": params}


def main(binary):
    with tempfile.TemporaryDirectory() as workspace:
        r = call(binary, "--jsonl", workspace, [
            cli("get_editor_contract"), cli("list_tools"), cli("inspect_document"),
            cli("not_a_tool"), cli("new_document", name="Contract", width=32, height=16),
            cli("edit_document", document_id=1, expected_revision=9, operations=[{"op": "layer.add"}]),
            cli("edit_document", document_id=1, expected_revision=1,
                operations=[{"op": "layer.add", "kind": "raster"}, {"op": "layer.delete", "layer_id": 9000}]),
            cli("inspect_document"),
        ])
        assert r[0]["ok"] and r[0]["result"]["schema_version"] == 1
        assert r[0]["result"]["mode"] == "standalone"
        assert r[0]["result"]["coordinates"]["origin"] == "top_left"
        assert {t["name"] for t in r[1]["result"]["tools"]} >= {"get_editor_contract", "edit_document", "preview_edit"}
        assert r[2]["error_code"] == "no_document"
        assert r[3]["error_code"] == "unknown_tool"
        assert r[5]["error_code"] == "revision_conflict" and "Revision conflict" in r[5]["error"]
        assert r[6]["error_code"] == "invalid_edit" and r[6]["operation_index"] == 2
        assert r[4]["result"] == r[7]["result"], "The failed batch must be atomic"
        r = call(binary, "--mcp", workspace, [
            mcp(1, "initialize", protocolVersion="2025-11-25"),
            mcp(2, "tools/list"),
            mcp(3, "tools/call", name="get_editor_contract", arguments={}),
            mcp(4, "tools/call", name="inspect_document", arguments={}),
        ])
        assert any(t["name"] == "get_editor_contract" for t in r[1]["result"]["tools"])
        assert r[2]["result"]["structuredContent"]["schema_version"] == 1
        assert r[3]["result"]["isError"] and r[3]["result"]["structuredContent"]["error_code"] == "no_document"


if __name__ == "__main__":
    main(str(Path(sys.argv[1]).resolve()))
