#!/usr/bin/env node
// format_test.mjs — sprintf in the JS VM must print like snprintf on the device.
//
//     node tasmota/tinyc/scripts/format_test.mjs
//
// Until 29.12.2026 the browser simulator dropped flags and width: "%04d" of 947
// gave "947" instead of "0947". Found by Thomas (futschikato), discussion #151.
// The expected texts are those of C printf.
import { compile } from '../idesrc/src/compiler.js';
import { VM } from '../idesrc/src/vm.js';

const T = [
    ['%d', '947', '947'], ['%04d', '947', '0947'], ['%6d', '947', '   947'], ['%-6d', '947', '947   '],
    ['%05d', '-42', '-0042'], ['%+d', '7', '+7'], ['%2d', '12345', '12345'], ['%.3d', '7', '007'],
    ['%02x', '10', '0a'], ['%04X', '48879', 'BEEF'], ['%x', '-1', 'ffffffff'], ['%#x', '255', '0xff'],
    ['%u', '-1', '4294967295'], ['%3u', '5', '  5'], ['%03o', '8', '010'], ['%c', '65', 'A'], ['%3c', '65', '  A'],
    ['%s', '"abc"', 'abc'], ['%6s', '"abc"', '   abc'], ['%-6s', '"abc"', 'abc   '], ['%.2s', '"abc"', 'ab'],
    ['%s', 's', 'a$&b'], ['%5s', 's', ' a$&b'], ['%.1f', '65.8', '65.8'],
];
let good = 0, bad = 0;
const run = (body) => {
    let out = '';
    try {
        const vm = new VM({ onOutput: (t) => { out += t; } });
        vm.load(compile(`char s[8];\nint main() {\n char b[80];\n strcpy(s, "a$&b");\n ${body}\n addLog(b);\n return 0;\n}\n`, { defines: [] }));
        vm.run();
    } catch (e) { out += `ERROR ${e.message}`; }
    return out.replace(/^\[LOG\] ?/, '').replace(/\n$/, '');
};
const check = (name, got, want) => {
    if (got === want) { good++; return; }
    bad++;
    console.log(`  ⚠ ${name}: got ${JSON.stringify(got)}, expected ${JSON.stringify(want)}`);
};
for (const [f, v, want] of T) {
    check(`sprintf ${f} ${v}`, run(`sprintf(b, "[${f}]", ${v});`), `[${want}]`);
    check(`sprintfAppend ${f} ${v}`, run(`strcpy(b, "<"); sprintfAppend(b, "[${f}]", ${v});`), `<[${want}]`);
}
check('several arguments', run('sprintf(b, "%02d:%02d:%02d %s", 7, 5, 0, "x");'), '07:05:00 x');

console.log(`${good} good, ${bad} bad`);
process.exit(bad === 0 ? 0 : 1);
