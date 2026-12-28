#!/usr/bin/env python3
"""
Fetches the full M5Burner public firmware catalog from m5burner-api.m5stack.com
and writes a compact, download-sorted assets/firmwares.json for Zero Flasher.
"""
import datetime
import json
import os
import re
import urllib.request

API_URL = "https://m5burner-api.m5stack.com/api/firmware"
OSS_PREFIX = "https://m5burner.oss-cn-shenzhen.aliyuncs.com/firmware/"
OUT_PATH = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets", "firmwares.json")


def main():
    req = urllib.request.Request(API_URL, headers={"User-Agent": "ZeroFlasher-CatalogSync/1.6"})
    with urllib.request.urlopen(req, timeout=120) as resp:
        data = json.loads(resp.read().decode("utf-8"))

    by_cat = {}
    for item in data:
        cat = (item.get("category") or "other").strip() or "other"
        by_cat.setdefault(cat, []).append(item)

    cat_order = sorted(by_cat.keys(), key=lambda c: len(by_cat[c]), reverse=True)
    out_list = []
    seen_ids = set()

    for cat in cat_order:
        items = sorted(by_cat[cat], key=lambda x: x.get("download", 0), reverse=True)
        for x in items:
            vers = [
                v for v in (x.get("versions") or [])
                if v.get("published") and str(v.get("file", "")).endswith(".bin")
            ]
            if not vers:
                continue
            latest = vers[-1]
            name = re.sub(r"[\r\n\t]+", " ", (x.get("name") or "")).strip()
            if not name:
                continue
            raw_id = str(x.get("fid") or x.get("_id") or name)
            slug = re.sub(r"[^a-zA-Z0-9_-]+", "-", raw_id).strip("-")[:32] or "fw"
            if slug in seen_ids:
                slug = f"{slug}-{len(out_list)}"
            seen_ids.add(slug)

            out_list.append({
                "id": slug,
                "name": name[:36],
                "device": cat,
                "chip": "ESP32",
                "version": str(latest.get("version") or ""),
                "offset": "0x0",
                "baud": 460800,
                "downloads": int(x.get("download") or 0),
                "url": OSS_PREFIX + latest["file"],
            })

    catalog = {
        "schema": 1,
        "source": "m5burner-api.m5stack.com",
        "updated_at": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%d"),
        "firmwares": out_list,
    }

    os.makedirs(os.path.dirname(OUT_PATH), exist_ok=True)
    with open(OUT_PATH, "w", encoding="utf-8") as f:
        json.dump(catalog, f, ensure_ascii=False, separators=(",", ":"))

    print(f"Updated {OUT_PATH}: {len(cat_order)} categories, {len(out_list)} firmwares")


if __name__ == "__main__":
    main()
