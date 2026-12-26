// AI-authored JavaScript port of the public-domain Stalin tak.sc.
function tak(x, y, z) {
  return y < x ? tak(tak(x - 1, y, z), tak(y - 1, z, x), tak(z - 1, x, y)) : z;
}

for (let i = 0; i < 1000; i++) {
  console.log(tak(18, 12, 6));
}
