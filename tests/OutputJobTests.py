"""Standalone JSONL/MCP job lifecycle checks; run --gpu with OpenGL 4.5."""

import argparse
import json
from pathlib import Path
import subprocess
import tempfile
import time


class Client:
    def __init__(self, binary, workspace, mcp=False):
        self.mcp = mcp
        self.number = 0
        self.process = subprocess.Popen([binary, "--mcp" if mcp else "--jsonl", str(workspace)],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, encoding="utf-8", bufsize=1)
        if mcp:
            self.rpc("initialize", {"protocolVersion": "2025-11-25"})
            tools = self.rpc("tools/list", {})["tools"]
        else:
            tools = self.call("list_tools")["result"]["tools"]
        assert {"start_output_job", "output_job_status", "cancel_output_job"} <= {t["name"] for t in tools}

    def exchange(self, request):
        self.process.stdin.write(json.dumps(request) + "\n")
        self.process.stdin.flush()
        line = self.process.stdout.readline()
        assert line, "agent closed stdout"
        return json.loads(line)

    def rpc(self, method, params):
        self.number += 1
        response = self.exchange({"jsonrpc": "2.0", "id": self.number, "method": method, "params": params})
        assert response["id"] == self.number and "result" in response, response
        return response["result"]

    def call(self, tool, **arguments):
        if self.mcp:
            reply = self.rpc("tools/call", {"name": tool, "arguments": arguments})
            result = reply["structuredContent"]
            return {**result, "ok": False} if reply["isError"] else {"ok": True, "result": result}
        return self.exchange({"tool": tool, "arguments": arguments})

    def ok(self, tool, **arguments):
        answer = self.call(tool, **arguments)
        assert answer["ok"], answer
        return answer["result"]

    def finish(self, job_id):
        deadline = time.monotonic() + 15
        progress = 0
        while time.monotonic() < deadline:
            result = self.ok("output_job_status", job_id=job_id)
            assert 0 <= progress <= result["progress_percent"] <= 100, result
            progress = result["progress_percent"]
            if result["status"] in ("completed", "failed", "cancelled"):
                return result
            time.sleep(0.01)
        raise AssertionError("job did not finish")

    def close(self):
        self.process.stdin.close()
        assert self.process.wait(timeout=5) == 0
        self.process.stdout.close()


def save_tests(client, root):
    doc = client.ok("new_document", name="Asynchronous", width=131, height=130)
    rev = {"document_id": doc["document_id"], "expected_revision": doc["revision"]}
    opts = {**rev, "kind": "save"}
    assert not client.call("start_output_job", path="../outside.gsp", **opts)["ok"]
    cancelled = client.ok("start_output_job", path="cancelled.gsp", **opts)
    assert cancelled["status"] == "queued" and cancelled["progress_percent"] == 0
    job = cancelled["job_id"]
    assert client.ok("cancel_output_job", job_id=job)["status"] == "cancelled"
    assert client.finish(job)["status"] == "cancelled" and not (root / "cancelled.gsp").exists()

    stale = client.ok("start_output_job", path="earlier.gsp", **opts)
    assert not client.call("start_output_job", path="busy.gsp", **opts)["ok"]
    newer = client.ok("edit_document", **rev, operations=[
        {"op": "document.crop_canvas", "x": 2, "y": 3, "width": 20, "height": 30}])
    result = client.finish(stale["job_id"])
    assert result["status"] == "completed" and result["progress_percent"] == 100
    assert result["source_revision"] == doc["revision"] and result["dirty"] is True
    assert not client.call("start_output_job", path="wrongrevision.gsp", **opts)["ok"]
    opts["expected_revision"] = newer["revision"]
    late = client.ok("start_output_job", path="late.gsp", **opts)
    (root / "late.gsp").write_bytes(b"do not replace")
    result = client.finish(late["job_id"])
    assert result["status"] == "failed" and (root / "late.gsp").read_bytes() == b"do not replace"
    assert not client.call("start_output_job", path="late.gsp", **opts)["ok"]
    saved = client.ok("start_output_job", path="late.gsp", overwrite=True, **opts)
    result = client.finish(saved["job_id"])
    assert result["status"] == "completed" and result["dirty"] is False
    assert (root / "late.gsp").read_bytes()[:12] == b"GRAPHITE\x06\0\0\0"
    assert (root / "earlier.gsp").read_bytes()[:12] == b"GRAPHITE\x01\0\0\0"
    assert not list(root.glob(".graphite-save-*"))


def export_test(client, root):
    doc = client.ok("new_document", name="GL output", width=128, height=96, background=[22, 99, 181, 255])
    revision = {"document_id": doc["document_id"], "expected_revision": doc["revision"]}
    job = client.ok("start_output_job", path="gpu.png", kind="export", **revision)
    result = client.finish(job["job_id"])
    assert result["status"] == "completed" and result["progress_percent"] == 100, result
    img = (root / "gpu.png").read_bytes()
    assert img[:8] == b"\x89PNG\r\n\x1a\n" and int.from_bytes(img[16:20], "big") == 128
    cancel = client.ok("start_output_job", path="gpu-cancel.png", kind="export", **revision)
    client.ok("cancel_output_job", job_id=cancel["job_id"])
    assert client.finish(cancel["job_id"])["status"] == "cancelled"
    assert not (root / "gpu-cancel.png").exists()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("binary")
    parser.add_argument("--gpu", action="store_true")
    args = parser.parse_args()
    for mcp in (False, True):
        with tempfile.TemporaryDirectory(prefix="graphite-jobs-") as directory:
            root = Path(directory)
            client = Client(args.binary, root, mcp)
            try:
                (export_test if args.gpu else save_tests)(client, root)
            finally:
                client.close()


if __name__ == "__main__":
    main()
