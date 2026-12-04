class Node { constructor(key) { this.key = key; this.left = null; this.right = null; } }
function insert(root, key) {
  if (root === null) return new Node(key);
  let cur = root;
  for (;;) {
    if (key < cur.key) { if (cur.left === null) { cur.left = new Node(key); break; } cur = cur.left; }
    else if (key > cur.key) { if (cur.right === null) { cur.right = new Node(key); break; } cur = cur.right; }
    else break;
  }
  return root;
}
function depth(n) { if (n === null) return 0; const a = depth(n.left), b = depth(n.right); return 1 + (a > b ? a : b); }
let seed = 42, root = null;
for (let i = 0; i < 300000; i++) { seed = (seed * 1664525 + 1013904223) % 4294967296; root = insert(root, seed % 1000003); }
console.log(depth(root));
