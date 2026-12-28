class Task { constructor(id, prio) { this.id = id; this.prio = prio; this.count = 0; this.state = 0; } run(n) { return 0; } }
class Idle extends Task { run(n) { this.count += 1; return (n * 3 + 1) % 1009; } }
class Worker extends Task { run(n) { this.count += 2; return (n + this.prio) % 1013; } }
class Handler extends Task { run(n) { this.count += 3; return (n * this.prio + 7) % 1019; } }
class Device extends Task { run(n) { this.count += 1; return n ^ this.id; } }
function main() {
  const tasks = [];
  for (let i = 0; i < 40; i++) {
    const k = i % 4;
    if (k === 0) tasks.push(new Idle(i, i % 5));
    else if (k === 1) tasks.push(new Worker(i, i % 7));
    else if (k === 2) tasks.push(new Handler(i, i % 3 + 1));
    else tasks.push(new Device(i, i % 2));
  }
  let acc = 0, n = 1;
  for (let r = 0; r < 120000; r++) for (const t of tasks) { n = t.run(n); acc += n; }
  console.log(acc, tasks[0].count, tasks[5].count);
}
main();
