# Test file template: collect results instead of stopping at the first failure.
let passed = 0
let failed = 0

func check(name, got, want):
    if deep_equal(got, want):
        passed += 1
    else:
        failed += 1
        print("FAIL", name, "got", got, "want", want)

func add(a, b):
    return a + b

check("add ints", add(2, 3), 5)
check("add floats", add(0.5, 0.25), 0.75)
check("arrays", [1, 2].map(x => x + 1), [2, 3])  # TODO: your cases
assert passed == 3, "unexpected pass count"
print("passed", passed, "failed", failed)
