from argparse import ArgumentParser
from collections import Counter, defaultdict
from pathlib import Path
import json
from tree_sitter import Language, Parser
import tree_sitter_c

arguments = ArgumentParser(description="Index direct calls in a checked-out ArmorPaint source tree.")
arguments.add_argument("source", type=Path)
arguments.add_argument("output", type=Path)
options = arguments.parse_args()
root = options.source
options.output.mkdir(parents=True, exist_ok=True)
paint = root / "paint/sources"
base = root / "base/sources"
sources = sorted(list(paint.rglob("*.c")) + list(paint.rglob("*.h")) +
                 [*base.glob("*.c"), *base.glob("*.h")])
parser = Parser(Language(tree_sitter_c.language()))
files, defines, calls = {}, defaultdict(set), defaultdict(set)

def descendants(node):
    yield node
    for child in node.named_children:
        yield from descendants(child)

def symbol(node):
    while node is not None:
        if node.type == "identifier":
            return node.text.decode()
        node = node.child_by_field_name("declarator")
    return None

for file in sources:
    path = str(file.relative_to(root))
    data = file.read_bytes()
    tree = parser.parse(data).root_node
    files[path] = {"loc": data.count(b"\n") + (not data.endswith(b"\n")),
                   "partial": tree.has_error, "functions": 0}
    for node in descendants(tree):
        if node.type != 'function_definition':
            continue
        name = symbol(node.child_by_field_name("declarator"))
        body = node.child_by_field_name("body")
        if not name or body is None:
            continue
        key = (path, name, node.start_point[0] + 1)
        files[path]["functions"] += 1
        defines[name].add(path)
        for child in descendants(body):
            if child.type == 'call_expression':
                target = child.child_by_field_name("function")
                if target is not None and target.type == "identifier":
                    calls[key].add(target.text.decode())

edges, function_edges = Counter(), set()
for (file, caller, line), invoked in calls.items():
    for target in invoked:
        possible = defines[target]
        if len(possible) == 1:
            target_file = next(iter(possible))
            if file != target_file:
                edges[file, target_file] += 1
                function_edges.add((file, caller, line, target_file, target))

def group(file):
    path = Path(file)
    if path.parts[0] == 'base':
        if path.name.startswith('iron_ui'):
            return 'Iron UI'
        return 'Iron / engine'
    if len(path.parts) == 3:
        return 'App root'
    return path.parts[2]

counts = defaultdict(Counter)
for file, attrs in files.items():
    counts[group(file)].update(files=1, lines=attrs['loc'], functions=attrs['functions'], partial=int(attrs['partial']))

clusters = Counter()
for (a, b), count in edges.items():
    if group(a) != group(b):
        clusters[group(a), group(b)] += count
print(json.dumps({"groups":counts, "unique_functions":sum(bool(paths) for paths in defines.values()), "edges":len(function_edges),
                  "module_pairs":len(edges), "clusters":[(a,b,v) for (a,b),v in clusters.most_common(18)],
                  "hotspots":[(a,b,v) for (a,b),v in edges.most_common(20)]}, indent=2))
with (options.output / "armorpaint-1.1-module-graph.tsv").open("w", encoding="utf-8") as f:
    f.write("source_file\ttarget_file\tdistinct_direct_call_pairs\n")
    for (source, target), count in sorted(edges.items()):
        f.write(f"{source}\t{target}\t{count}\n")
with (options.output / "armorpaint-1.1-source-index.tsv").open("w", encoding="utf-8") as f:
    f.write("file\tlines\tparsed_function_definitions\tcontains_unparsed_syntax\n")
    for path, attrs in files.items():
        f.write(f"{path}\t{attrs['loc']}\t{attrs['functions']}\t{int(attrs['partial'])}\n")
