// AI-authored Node.js port of the Ruby compiler blog worker workloads.
const {isMainThread, parentPort, Worker, workerData} = require('node:worker_threads');

function oddPrime(number) {
  for (let divisor = 3; divisor * divisor <= number; divisor += 2) {
    if (number % divisor === 0) return false;
  }
  return true;
}

function fib(n) {
  return n < 2 ? n : fib(n - 1) + fib(n - 2);
}

function work({kind, workers, id}) {
  let total = 0;
  if (kind === 'primes') {
    for (let n = 3 + 2 * id; n < 2_000_000; n += 2 * workers) {
      if (oddPrime(n)) total++;
    }
  } else {
    for (let i = 0; i < 24 / workers; i++) total += fib(30);
  }
  return total;
}

if (isMainThread) {
  const kind = process.argv[2];
  const workers = Number(process.argv[3]);
  if (!['primes', 'fib'].includes(kind) || workers < 1 || !Number.isInteger(workers) || 24 % workers !== 0) {
    throw new Error('expected a workload and a positive divisor of 24');
  }
  const handles = Array.from({length: workers}, (_, id) => new Promise((resolve, reject) => {
    const worker = new Worker(__filename, {workerData: {kind, workers, id}});
    worker.once('message', resolve);
    worker.once('error', reject);
    worker.once('exit', code => { if (code !== 0) reject(new Error(`worker exited ${code}`)); });
  }));
  Promise.all(handles).then(totals => console.log(totals.reduce((a, b) => a + b, kind === 'primes' ? 1 : 0)));
} else {
  parentPort.postMessage(work(workerData));
}
