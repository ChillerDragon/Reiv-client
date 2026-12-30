"""Prepare atlas inputs and the Reiv catalog from Microsoft's Fluent Emoji ZIP."""

import argparse
import json
from pathlib import Path
from zipfile import ZipFile


TONE_INDEX = {"Default": 0, "Light": 1, "Medium-Light": 2, "Medium": 3, "Medium-Dark": 4, "Dark": 5}
GROUPS = {
    "Smileys & Emotion": 0, "People & Body": 1, "Animals & Nature": 2, "Food & Drink": 2,
    "Travel & Places": 2, "Activities": 3, "Objects": 3, "Symbols": 3, "Flags": 3,
}
FREQUENT = ("👍", "❤️", "😂", "🔥", "👋", "👎", "💔", "😭", "😍", "😎", "😮", "😢", "😡", "🤔", "😊")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    with ZipFile(args.archive) as archive:
        names = archive.namelist()
        metadata = {
            name.rsplit("/", 1)[0]: json.loads(archive.read(name))
            for name in names if "/assets/" in name and name.endswith("/metadata.json")
        }
        entries = {}
        for path in names:
            if "/3D/" not in path or not path.endswith(".png"):
                continue
            folder = path.split("/3D/")[0]
            base, tone = folder, ""
            if folder not in metadata:
                base, tone = folder.rsplit("/", 1)
            item = metadata[base]
            codepoints = item["unicodeSkintones"][TONE_INDEX[tone]] if tone else item["unicode"]
            emoji = "".join(chr(int(code, 16)) for code in codepoints.split())
            name = item["cldr"]
            keywords = " ".join(dict.fromkeys([name, *item.get("keywords", []), tone.lower()]))
            entries.setdefault(emoji, (GROUPS[item["group"]], name, keywords.strip(), path))
        order = sorted(entries, key=lambda emoji: (
            FREQUENT.index(emoji) if emoji in FREQUENT else len(FREQUENT), *entries[emoji][:2], emoji,
        ))
        cpp = []
        for index, emoji in enumerate(order):
            group, _, keywords, path = entries[emoji]
            (args.output / f"{index:04d}.png").write_bytes(archive.read(path))
            cpp.append(f"\t{{{json.dumps(emoji, ensure_ascii=False)}, {json.dumps(keywords, ensure_ascii=False)}, {group}, {index}}},\n")
        (args.output / "reiv_emoji_catalog.inc").write_text("".join(cpp), encoding="utf-8")
        (args.output / "rise_emoji_reactions.txt").write_text("\n".join(order) + "\n", encoding="utf-8")
        (args.output / "reiv-emojis-MIT.txt").write_bytes(archive.read(next(n for n in names if n.count("/") == 1 and n.endswith("/LICENSE"))))
        print(f"{len(order)} unique Unicode emoji from {len(metadata)} Fluent Emoji entries")


if __name__ == "__main__":
    main()
