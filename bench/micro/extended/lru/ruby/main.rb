# AI-authored LRU port: Ruby Hash insertion order stores the eviction queue.
capacity = Integer(ARGV.fetch(0, "100"))
operations = Integer(ARGV.fetch(1, "1000"))
cache = {}
seed0, seed1, hits = 0, 1, 0
key_space = capacity * 10
operations.times do
  seed0 = (1103515245 * seed0 + 12345) & 0x7fffffff
  seed1 = (1103515245 * seed1 + 12345) & 0x7fffffff
  key = seed0 % key_space
  cache.delete(key)
  cache.shift if cache.length == capacity
  cache[key] = key
  key = seed1 % key_space
  value = cache.delete(key)
  if value
    hits += 1
    cache[key] = value
  end
end
puts hits, operations - hits
