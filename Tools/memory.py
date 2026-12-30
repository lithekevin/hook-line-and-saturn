# Which kind of memory grew during a run with -llmcsv. Usage: python Tools/memory.py <LLM csv file>
import csv, sys
rows = list(csv.reader(open(sys.argv[1], encoding="utf-8-sig", errors="replace")))
head = rows[0]
data = [r for r in rows[1:] if len(r) >= len(head) - 2]
def val(r, i):
    try: return float(r[i])
    except (ValueError, IndexError): return 0.0
n = len(data)
picks = [data[int(n * q)] for q in (0.35, 0.65)] + [data[-2]]
out = sorted(((val(picks[2], i) - val(picks[0], i), h, [val(p, i) for p in picks]) for i, h in enumerate(head) if h.strip()), key=lambda x: -abs(x[0]))
print(n, "samples; MB grown between 35% and the end, then the values at 35%, 65% and the end")
for grown, name, v in out[:14]: print("  %+8.2f  %-34s %9.2f %9.2f %9.2f" % (grown, name[:34], *v))
