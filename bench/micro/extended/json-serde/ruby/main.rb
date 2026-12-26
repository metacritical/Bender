# AI-authored port: the harness digests the two compact serializations.
require "json"

name = ARGV.fetch(0, "sample")
count = Integer(ARGV.fetch(1, "3"))
source = File.read("#{name}.json", encoding: "bom|utf-8")
puts JSON.generate(JSON.parse(source))
puts JSON.generate(Array.new(count) { JSON.parse(source) })
