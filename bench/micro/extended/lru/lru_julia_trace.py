"""AI-authored diagnostic wrapper around the pinned extended Julia LRU port."""
from hashlib import sha256
from pathlib import Path
import shutil

from qualification_runtime import replace_once

SOURCE = Path(__file__).resolve().parent/'julia/lru.jl'
PIN = 'c801991f655708d15ebd52d7511e5eeb2b93d768a7977b73f14102431b1ad0fa'
WITNESS = '''
const trace_victim = Ref{Union{Int,Nothing}}(nothing)

function trace_row(op, i, seed, key, value, l)
    keys = Int[]
    prev = nothing
    node = l.head
    while node !== nothing
        @assert length(keys) < l.size
        @assert node.prev === prev && get(l.map, node.key, nothing) === node
        @assert node.key == node.value
        push!(keys, node.key)
        prev = node
        node = node.next
    end
    @assert prev === l.tail && length(keys) == length(l.map)
    println(op, ' ', i, ' ', seed, ' ', key, ' ', value === nothing ? "-" : string(value), '|', join(keys, ','))
end

'''


def instrument(text):
    text = replace_once(text,'function put!(l::LRU',WITNESS+'function put!(l::LRU')
    text = replace_once(text,'        delete!(l.map, old.key)',
        '        trace_victim[] = old.key\n        delete!(l.map, old.key)\n        @assert !haskey(l.map, old.key)')
    text = replace_once(text,'    for _ in 1:n','    for i in 0:n-1')
    text = replace_once(text,'        put!(l, n0, n0)',
        '        trace_victim[] = nothing\n        put!(l, n0, n0)\n        trace_row("P", i, s0, n0, trace_victim[], l)')
    return replace_once(text,'        if get!(l, n1) === nothing; missed += 1; else hit += 1; end',
        '        value = get!(l, n1)\n        if value === nothing; missed += 1; else hit += 1; end\n'
        '        trace_row("G", i, s1, n1, value, l)')


def commands(work, env):
    tool = env.get('JULIA','julia')
    found = shutil.which(tool,path=env.get('PATH'))
    if not found:
        raise ValueError(f'requested LRU Julia trace requires Julia ({tool})')
    raw = SOURCE.read_bytes()
    if sha256(raw).hexdigest() != PIN:
        raise ValueError('Julia LRU trace source drift')
    trace = work/'lru-trace.jl'
    trace.write_text(instrument(raw.decode('utf-8')),encoding='utf-8')
    depot = work/'julia-depot'
    depot.mkdir()
    env.update(JULIA_DEPOT_PATH=str(depot),JULIA_LOAD_PATH='@stdlib',JULIA_NUM_THREADS='1')
    prefix = [Path(found).absolute(),'--startup-file=no','--threads=1']
    return [*prefix,SOURCE], [*prefix,trace]
