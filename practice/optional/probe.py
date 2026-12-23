"""Small closed-loop probe for llama-server /completion. Python 3.10+, CPU-friendly."""
import argparse
import json
import math
import sys
import time
from concurrent.futures import ThreadPoolExecutor, as_completed
from urllib.request import Request, urlopen


def measure(index, args):
    long = args.mix and index % 5 == 4
    text = "The service has a bounded request queue. " * (48 if long else 1)
    body = dict(prompt=f"Case {index}. {text}Explain how to handle overload in three steps:",
                n_predict=args.tokens, temperature=0, cache_prompt=False, stream=True)
    req = Request("http://127.0.0.1:8080/completion", json.dumps(body).encode(),
                  {"Content-Type": "application/json"})
    row = dict(id=index, group="long" if long else "short", concurrency=args.concurrency,
               limit=args.tokens, ok=False)
    first = None
    start = time.perf_counter()
    try:
        with urlopen(req, timeout=args.timeout) as response:
            for line in response:
                if not line.startswith(b"data:"):
                    continue
                raw = line[5:].strip()
                if raw == b"[DONE]":
                    break
                event = json.loads(raw)
                if "error" in event:
                    raise ValueError(str(event["error"])[:160])
                if first is None and event.get("content"):
                    first = time.perf_counter()
                if event.get("stop") is True:
                    usage = event.get("timings") or {}
                    n = usage.get("predicted_n", event.get("tokens_predicted"))
                    if first is None or not isinstance(n, int) or n < 1:
                        raise ValueError("Missing streamed text or final token count")
                    row.update(ok=True, output_tokens=n, prompt_eval=usage.get("prompt_n"),
                               ttft_ms=round(1000 * (first - start), 3))
                    break
            else:
                raise ValueError("Stream ended without a final stop event")
            if not row["ok"]:
                raise ValueError("Missing final stop event")
    except (OSError, ValueError, TypeError, AttributeError) as exc:
        row.update(ok=False, error=str(exc)[:200])
    row["elapsed_ms"] = round(1000 * (time.perf_counter() - start), 3)
    return row


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("-n", "--requests", type=int, default=20)
    parser.add_argument("-c", "--concurrency", type=int, default=1)
    parser.add_argument("--tokens", type=int, default=32)
    parser.add_argument("--mix", action="store_true", help="Make every fifth prompt longer")
    parser.add_argument("--timeout", type=int, default=120, help="Socket timeout in seconds")
    args = parser.parse_args()
    if not (1 <= args.concurrency <= min(32, args.requests) and args.tokens > 0 and args.timeout > 0):
        parser.error("Require 1 <= concurrency <= min(32, requests) and positive tokens/timeout")
    warm = measure(0, args)
    if not warm["ok"]:
        sys.exit(f"Warmup failed: {warm['error']}")
    rows = []
    start = time.perf_counter()
    with ThreadPoolExecutor(args.concurrency) as pool:
        futures = [pool.submit(measure, i, args) for i in range(args.requests)]
        for job in as_completed(futures):
            rows.append(job.result())
    wall = time.perf_counter() - start
    for row in rows:
        print(json.dumps(row))
    good = [r for r in rows if r["ok"]]
    rate = sum(r["output_tokens"] for r in good) / wall
    print(f"ok={len(good)}/{len(rows)} wall={wall:.2f}s output_tokens/s={rate:.2f}", file=sys.stderr)
    for group in ("short", "long"):
        part = [r for r in rows if r["group"] == group]
        times = sorted(r["ttft_ms"] for r in part if r["ok"])
        if part:
            stats = " ".join(f"p{p}={times[math.ceil(len(times)*p/100)-1]:.1f}ms"
                             for p in (50, 95) if times)
            print(f"{group} ok={len(times)}/{len(part)} TTFT {stats}", file=sys.stderr)
    return int(len(good) != len(rows))


if __name__ == "__main__":
    sys.exit(main())
