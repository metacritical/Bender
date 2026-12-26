# AI-authored port: allocate nodes with a cached hash and walk to verify it.
def tree(depth)
  depth == 0 ? [1, nil, nil, nil] : [nil, tree(depth - 1), tree(depth - 1), nil]
end

def hash_tree(node)
  node[3] ||= node[0] || (hash_tree(node[1]) + hash_tree(node[2]))
end

def valid_tree?(node)
  !node[3].nil? && (node[0] || (valid_tree?(node[1]) && valid_tree?(node[2]))) ? true : false
end

depth = [6, Integer(ARGV.fetch(0, "6"))].max
stretch = tree(depth + 1)
puts "stretch tree of depth #{depth + 1}\t root hash: #{hash_tree(stretch)} check: #{valid_tree?(stretch)}"
stretch = nil
long_lived = tree(depth)
4.step(depth, 2) do |d|
  iterations = 1 << (depth + 4 - d)
  total = 0
  iterations.times { total += hash_tree(tree(d)) }
  puts "#{iterations}\t trees of depth #{d}\t root hash sum: #{total}"
end
puts "long lived tree of depth #{depth}\t root hash: #{hash_tree(long_lived)} check: #{valid_tree?(long_lived)}"
