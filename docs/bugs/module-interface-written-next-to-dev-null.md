# `-c t.c -o /dev/null` fails when a system header is a module

```
$ printf '#include <stddef.h>\n' > t.c && armv8m-tcc -c t.c -o /dev/null
.../stddef.yc:37: error: cannot write the module interface '/dev/stddef.ymi'
```

(for a source that includes a header whose module has no installed interface yet). The interface built on demand is
written beside the output file. Scripts that only want the diagnostics use `-o /dev/null`;
`tests/ir_tests/categorize_compile_failures.py` is one of them.

Direction: when the output's directory is not writable, or the output is not a regular file, build the interface in
memory or in a temporary file.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: The on-demand interface writer in frontend/gen/decl/module.c (yasc_ymi_path with a NULL dir, yasc_write_if_changed_but) must detect a non-regular or unwritable output and keep the interface in memory or a temporary file, which touches how importers find it.)
