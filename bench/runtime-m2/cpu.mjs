function run(n) {
  let x = 1;
  for (let i = 0; i < n; i++) x = (x * 16807) % 2147483647;
  return x;
}
const t = performance.now();
const result = run(100000000);
console.log(performance.now() - t, result);
