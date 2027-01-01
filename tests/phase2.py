import json
import subprocess
import tempfile
from pathlib import Path


def run(mode, source, *args):
    with tempfile.TemporaryDirectory() as folder:
        path = Path(folder) / 'input.bminor'
        path.write_text(source)
        result = subprocess.run(['./bminor', mode, str(path), *map(str, args)], capture_output=True, text=True, timeout=3)
        if mode != '--typed-ast':
            return result.returncode, json.loads(result.stdout)
        return result.returncode, result.stdout


valid = '''sum: function integer (a: integer, b: integer);
sum: function integer (a: integer, b: integer) = {
    total: integer = a + b;
    return total;
}
main: function void () = {
    values: array [2] integer = {1, 2};
    answer: integer = sum(values[0], values[1]);
    if (answer > 0) print answer;
}
'''
code, diagnostics = run('--check', valid)
assert code == 0 and diagnostics == [], diagnostics
code, tree = run('--typed-ast', valid)
assert code == 0 and 'BinaryExpr + : integer' in tree and 'CallExpr : integer' in tree

invalid = '''f: function integer (x: integer) = {
    a: integer;
    print a;
    a = true;
    if (1) print missing;
    return false;
}
main: function void () = {
    arr: array [2] integer = {1, 2};
    print arr[false];
    print f("bad", 3);
    print @ + ;
}
'''
code, diagnostics = run('--check', invalid)
assert code == 1
messages = [item['message'] for item in diagnostics]
for part in ('before initialization', 'assignment type mismatch', 'condition must be boolean',
             'undefined symbol', 'return type mismatch', 'array index', 'wrong number of arguments',
             'argument type mismatch', 'unknown character', 'expected expression'):
    assert any(part in message for message in messages), (part, messages)
assert all(set(('severity', 'message', 'file', 'line', 'column', 'length')) <= set(item) for item in diagnostics)

scope = '''main: function void () = {
    value: integer = 1;
    {
        value: boolean = true;
        print value;
    }
    print value;
}
'''
code, diagnostics = run('--check', scope)
assert code == 0 and any('shadows' in item['message'] for item in diagnostics)
_, inner = run('--hover', scope, 5, 16)
_, outer = run('--hover', scope, 7, 12)
assert inner['type'] == 'boolean' and inner['line'] == 4
assert outer['type'] == 'integer' and outer['line'] == 2
_, symbols = run('--symbols', scope)
assert len([symbol for symbol in symbols if symbol['name'] == 'value']) == 2
_, suggestions = run('--complete', scope, 5, 15)
values = [item for item in suggestions if item['name'] == 'value']
assert len(values) == 1 and values[0]['type'] == 'boolean'
_, suggestions = run('--complete', scope, 7, 11)
values = [item for item in suggestions if item['name'] == 'value']
assert len(values) == 1 and values[0]['type'] == 'integer'

declarations = '''f: function integer (n: integer);
main: function void () = { print f(1); print later; }
f: function integer (n: boolean) = { return 1; }
later: integer = 3;
'''
_, diagnostics = run('--check', declarations)
messages = [item['message'] for item in diagnostics]
assert any('incompatible declaration' in message for message in messages)
assert any("undefined symbol 'later'" in message for message in messages)

_, diagnostics = run('--check', 'main: function void () = { x: integer; x: boolean; }')
assert any('duplicate' in item['message'] for item in diagnostics)
_, diagnostics = run('--check', 'main: function void () = { a: array [true] integer; print a[0]; }')
assert any('array size must be integer' in item['message'] for item in diagnostics)

partial = '''take: function void (n: integer);
main: function void () = {
    zebra: integer = 1;
    alpha: boolean = true;
    take(
'''
_, suggestions = run('--complete', partial, 5, 10)
assert [item['name'] for item in suggestions][:2] == ['zebra', 'alpha'], suggestions
_, suggestions = run('--complete', partial.replace('take(\n', 'take(ze\n'), 5, 12)
assert [item['name'] for item in suggestions] == ['zebra'], suggestions
_, suggestions = run('--complete', 'x: int', 1, 7)
assert any(item['name'] == 'integer' and item['kind'] == 'type' for item in suggestions)

branch = '''main: function void () = {
    x: integer;
    if (true) x = 1;
    print x;
}
'''
_, diagnostics = run('--check', branch)
assert any('before initialization' in item['message'] for item in diagnostics)
print('Phase 2 tests passed.')
