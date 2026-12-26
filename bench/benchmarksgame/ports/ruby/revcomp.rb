# AI-authored port of the panel's reverse-complement workload.
def write_record(bases)
  reversed = bases.reverse.tr("ACGTUMRWSYKVHDBNacgtumrwsykvhdbn", "TGCAAKYWSRMBDHVNTGCAAKYWSRMBDHVN")
  offset = 0
  while offset < reversed.length
    puts reversed[offset, 60]
    offset += 60
  end
end

bases = ""
STDIN.each_line do |line|
  if line.start_with?(">")
    write_record(bases)
    bases = ""
    print line
  else
    bases << line.chomp
  end
end
write_record(bases)
