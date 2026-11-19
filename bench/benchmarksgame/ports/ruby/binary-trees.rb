# AI-authored (agent-generated) Ruby port of bench/benchmarksgame/binary-trees.ben.
# Same two-slot node shape and allocation/walk pattern as the reference.
# Usage: ruby binary-trees.rb N
def bottom_up_tree(depth)
  return [nil, nil] if depth == 0
  node = [nil, nil]
  node[0] = bottom_up_tree(depth - 1)
  node[1] = bottom_up_tree(depth - 1)
  node
end

def item_check(tree)
  if tree[0]
    1 + item_check(tree[0]) + item_check(tree[1])
  else
    1
  end
end

n = (ARGV[0] || "10").to_i
min_depth = 4
max_depth = min_depth > n ? min_depth : n
stretch_depth = max_depth + 1

stretch = bottom_up_tree(stretch_depth)
puts "stretch tree of depth #{stretch_depth}\t check: #{item_check(stretch)}"
stretch = nil

long_lived = bottom_up_tree(max_depth)

d = min_depth
while d <= max_depth
  iterations = 1 << (max_depth - d + min_depth)
  check = 0
  iterations.times { check += item_check(bottom_up_tree(d)) }
  puts "#{iterations}\t trees of depth #{d}\t check: #{check}"
  d += 2
end

puts "long lived tree of depth #{max_depth}\t check: #{item_check(long_lived)}"
