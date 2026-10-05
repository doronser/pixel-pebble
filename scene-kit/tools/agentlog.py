import json, sys
n = int(sys.argv[2]) if len(sys.argv) > 2 else 25
rows = []
for line in open(sys.argv[1]):
    try: e = json.loads(line)
    except: continue
    if e.get("type") == "assistant":
        for c in e["message"].get("content", []):
            if c.get("type") == "text" and c["text"].strip():
                rows.append("TEXT: " + c["text"].strip().replace("\n", " ")[:300])
            elif c.get("type") == "tool_use":
                inp = c["input"]
                desc = inp.get("command") or inp.get("file_path") or inp.get("description") or str(inp)[:100]
                rows.append(f"{c['name']}: " + str(desc).replace("\n", " ")[:160])
    elif e.get("type") == "result":
        rows.append(f"RESULT: turns={e.get('num_turns')} cost=${e.get('total_cost_usd')} dur={e.get('duration_ms',0)/60000:.1f}min subtype={e.get('subtype')}")
print(f"{len(rows)} events")
print("\n".join(rows[-n:]))
