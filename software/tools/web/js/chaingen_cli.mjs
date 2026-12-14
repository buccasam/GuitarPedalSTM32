// The chain editor's code generator (chaingen.js) for the helper, so a hosted server writes chain files itself
// rather than taking C++ from the page: serve.py --hosted runs this with Node.
//
//   node chaingen_cli.mjs < {"name": ..., "graph": {...}, "modules": [...]}
//   -> {"problems": [...]} or {"source": "..."}
//
// serve.py checks the graph's every field before this runs; check() here is the editor's own, so the server
// refuses what the editor would.
import { check, generate } from './chaingen.js';

let input = '';
process.stdin.setEncoding('utf8');
process.stdin.on('data', (d) => { input += d; });
process.stdin.on('end', () => {
  const { name, graph, modules } = JSON.parse(input);
  const problems = check(graph, modules);
  process.stdout.write(JSON.stringify(problems.length ? { problems } : { source: generate(name, graph, modules) }));
});
