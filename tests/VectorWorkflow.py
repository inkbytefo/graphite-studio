"""Exercise editable SVG, raster/vector composition and GSP through the real agent."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

binary = Path(sys.argv[1]).resolve()

def emblem(crest=142):
    return f"""<svg width="480" height="360" viewBox="0 0 480 360">
<path d="M 240 36 C 309 36 367 94 367 163 C 367 231 309 290 240 290 C 171 290 113 231 113 163 C 113 94 171 36 240 36 Z
M 240 54 C 300 54 349 103 349 163 C 349 223 300 272 240 272 C 180 272 131 223 131 163 C 131 103 180 54 240 54 Z"
 fill="#d6a56a" fill-rule="evenodd"/>
<path d="M 240 78 C 283 78 319 114 319 158 C 319 195 296 225 261 240 C 279 207 270 159 235 {crest}
 C 204 129 171 143 161 167 C 151 111 189 78 240 78 Z" fill="#59ada8"/>
<path d="M 145 211 C 176 177 211 181 231 202 C 212 201 185 209 179 238 C 162 233 153 222 145 211 Z" fill="#d6a56a"/>
<path d="M 166 227 C 204 231 218 272 285 241 M 160 247 C 212 254 252 289 302 249" fill="none" stroke="#84c4bc" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/>
<polygon points="325,95 329,110 344,114 329,118 325,133 321,118 306,114 321,110" fill="#f5d6a4"/>
<path d="M 144 319 H 195 L 206 313 H 273 L 284 319 H 336 M 176 331 H 304" fill="none" stroke="#9aa7a9" stroke-width="2" stroke-linecap="round"/>
</svg>"""

def test(workspace):
    app = subprocess.Popen([str(binary), "--jsonl", str(workspace)], stdin=subprocess.PIPE,
                           stdout=subprocess.PIPE, text=True)

    def raw(tool, **kwargs):
        app.stdin.write(json.dumps({"tool": tool, "arguments": kwargs}) + "\n")
        app.stdin.flush()
        line = app.stdout.readline()
        assert line, (tool, app.poll())
        return json.loads(line)

    def call(tool, **kwargs):
        reply = raw(tool, **kwargs)
        assert reply["ok"], (tool, reply)
        return reply["result"]
    try:
        doc = call("new_document", name="Ay Kapisi | Eclipse relief", width=480, height=360,
                   background=[19, 35, 49, 255])
        doc_id = doc["document_id"]
        rev = doc["revision"]
        def edit(*ops):
            nonlocal rev
            r = call("edit_document", document_id=doc_id, expected_revision=rev, operations=ops)
            rev = r["revision"]
            return r
        def file(tool, path):
            return call(tool, document_id=doc_id, expected_revision=rev, path=path, overwrite=True)

        edit({"op":"brush.stroke","points":[[46,246],[225,237],[399,243]],"size":40,
              "color":[.25,.45,.50,1],"opacity":.40})
        mixed = edit({"op":"layer.add","kind":"vector","name":"Eclipse relief | editable paths"},
                     {"op":"vector.replace","svg":emblem()})
        assert mixed["layers"][-1]["kind"]=="vector" and mixed["layers"][-1]["vector_shapes"]==6
        assert mixed["target"]=="vectors"
        rgba=lambda x,y:call("sample_pixel",x=x,y=y)["rgba"]
        assert rgba(240,43)==[214,165,106,255]  # the gold rim
        assert rgba(241,65)==[19,35,49,255]     # the compound hole reveals raster
        assert rgba(241,228)!=[19,35,49,255]    # raster stroke beneath the vectors
        file("export_image","before.png")
        edit({"op":"vector.replace","svg":emblem(184)})
        file("export_image","changed.png")
        assert (workspace/"before.png").read_bytes() != (workspace/"changed.png").read_bytes()
        rev=call("undo_document",document_id=doc_id,expected_revision=rev)["revision"]
        file("export_image","undo.png")
        assert (workspace/"before.png").read_bytes()==(workspace/"undo.png").read_bytes()
        failed=raw("edit_document",document_id=doc_id,expected_revision=rev,
                   operations=[{"op":"vector.replace","svg":"<svg><script/></svg>"}])
        assert not failed["ok"] and call("inspect_document")["revision"]==rev
        file("save_document","Ay-Kapisi.gsp")
        file("export_vector_svg","Ay-Kapisi.svg")
        call("close_document",document_id=doc_id,expected_revision=rev)
        opened=call("open_document",path="Ay-Kapisi.gsp")
        doc_id,rev=opened["document_id"],opened["revision"]
        assert opened["layers"][-1]["vector_shapes"]==6
        file("export_image","Ay-Kapisi.png")
        assert (workspace/"before.png").read_bytes()==(workspace/"Ay-Kapisi.png").read_bytes()
        call("close_document",document_id=doc_id,expected_revision=rev)
        imported=call("open_document",path="Ay-Kapisi.svg")
        assert imported["width"]==480 and len(imported["layers"])==1 and imported["layers"][0]["vector_shapes"]==6
        assert rgba(241,65)[3]==0
        print("Eclipse relief: editable compound paths, mixed PNG, undo, exact GSP reopen and SVG reimport.")
    finally:
        app.stdin.close()
        assert app.wait(timeout=10)==0

result_dir=os.environ.get("GRAPHITE_VECTOR_EVIDENCE")
if result_dir:
    directory=Path(result_dir).resolve()
    directory.mkdir(parents=True,exist_ok=True)
    test(directory)
else:
    with tempfile.TemporaryDirectory() as tmp:
        test(Path(tmp))
