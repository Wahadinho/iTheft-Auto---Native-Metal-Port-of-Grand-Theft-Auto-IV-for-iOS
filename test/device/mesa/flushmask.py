# Adds TU_FLUSH_MASK=<hex tu_cmd_flush_bits>: ORed into every flush, like TU_DEBUG=flushall,
# for bisecting which flush bit a misbehaving app needs (mesa issue 15792).
import sys
p = sys.argv[1] + "/src/freedreno/vulkan/tu_cmd_buffer.cc"
s = open(p).read()
old = """   if (TU_DEBUG(SYNCDRAW))
      flushes |= TU_CMD_FLAG_WAIT_MEM_WRITES |
                 TU_CMD_FLAG_WAIT_FOR_IDLE |
                 TU_CMD_FLAG_WAIT_FOR_ME;
"""
new = old + """
   static const uint32_t extra_flushes = [] {
      const char *v = getenv("TU_FLUSH_MASK");
      return v ? (uint32_t) strtoul(v, NULL, 16) : 0u;
   }();
   flushes |= (enum tu_cmd_flush_bits) extra_flushes;
"""
if "TU_FLUSH_MASK" not in s:
    assert s.count(old) == 1
    s = s.replace(old, new)
    open(p, "w").write(s)
    print("patched")
else:
    print("already patched")
