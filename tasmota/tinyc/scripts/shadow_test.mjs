#!/usr/bin/env node
// shadow_test.mjs — a program variable must win over a built-in constant.
//
//     node tasmota/tinyc/scripts/shadow_test.mjs
//
// The compiler predefines short names (r, w, a as file modes, RED, BLUE, ...).
// Until 28.12.2026 a GLOBAL variable of such a name was read as the constant,
// and a float array `w` lost its decimals (65.8 -> 65.0). Found by Thomas
// (futschikato), discussion #150. Every program below runs in the JS VM.
import { compile } from '../idesrc/src/compiler.js';
import { VM } from '../idesrc/src/vm.js';

let good = 0, bad = 0;
const check = (name, src, want) => {
    let out = '';
    try {
        const vm = new VM({ onOutput: (t) => { out += t; } });
        vm.load(compile(src, { defines: [] }));
        vm.run();
    } catch (e) { out += `ERROR ${e.message}`; }
    const got = out.replace(/\[LOG\]\s*/g, '').trim().split(/\s*\n\s*/).join('|');
    if (got === want) { good++; return; }
    bad++;
    console.log(`  ⚠ ${name}: got ${JSON.stringify(got)}, expected ${JSON.stringify(want)}`);
};
const prog = (globals, body) => `${globals}\nint main() {\n char b[80];\n ${body}\n return 0;\n}\n`;

for (const n of ['r', 'w', 'a', 'RED', 'x1']) {
    check(`global float array ${n}`,
        prog(`float ${n}[4];`, `float g = 65.8; ${n}[0] = g; sprintf(b, "%.1f", ${n}[0]); addLog(b);`), '65.8');
    check(`global int ${n}`,
        prog(`int ${n} = 7;`, `${n} = ${n} + 5; int y = ${n} + 1; sprintf(b, "%d", y); addLog(b);`), '13');
    check(`global float ${n}`,
        prog(`float ${n} = 1.5;`, `float y = ${n} + 1.0; sprintf(b, "%.2f", y); addLog(b);`), '2.50');
    check(`global char array ${n}`,
        prog(`char ${n}[20];`, `strcpy(${n}, "hallo"); strcpy(b, ${n}); addLog(b);`), 'hallo');
    check(`local char array ${n}`,
        prog('', `char ${n}[20]; strcpy(${n}, "hallo"); strcpy(b, ${n}); addLog(b);`), 'hallo');
    check(`function uses global ${n}`,
        `int ${n} = 40;\nint f(int p) { return p + ${n}; }\n` + prog('', `sprintf(b, "%d", f(2)); addLog(b);`), '42');
}
// The constants themselves keep working when nobody takes the name.
check('built-in r w a', prog('', 'sprintf(b, "%d%d%d", r, w, a); addLog(b);'), '012');
check('#define replaces a built-in', prog('#define w 9', 'sprintf(b, "%d", w); addLog(b);'), '9');
// fileOpen(path, w) means the file mode, also next to a global called w.
const code = (src) => Buffer.from(compile(src, { defines: [] }).binary).toString('hex');
const mode = (m) => prog('int w = 77;', `int h = fileOpen("/x", ${m}); fileClose(h);`);
if (code(mode('w')) === code(mode('1'))) good++;
else { bad++; console.log('  ⚠ fileOpen(path, w) with a global w is not mode 1'); }

console.log(`${good} good, ${bad} bad`);
process.exit(bad === 0 ? 0 : 1);
