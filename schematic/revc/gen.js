// Writes build.gen.js (schematic placement) for EasyEDA invoke --code-file.
const fs = require('fs');
const { parts } = require('./netlist');
const { L, T } = require('./layout');
const tmpl = fs.readFileSync(__dirname + '/build.tmpl.js', 'utf8');
fs.writeFileSync(__dirname + '/build.gen.js', tmpl.replace('__PARTS__', JSON.stringify(parts)).replace('__LAYOUT__', JSON.stringify(L)).replace('__TITLES__', JSON.stringify(T)));
const miss = parts.filter(p => !L[p.ref]).map(p => p.ref);
console.log('ok', parts.length, 'missing layout:', miss);
