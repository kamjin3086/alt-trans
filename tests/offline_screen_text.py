#!/usr/bin/env python3
"""Offline integration check. Requires Pillow, Noto Sans CJK SC, and both model packs."""

import argparse
import base64
import io
import json
import os
from pathlib import Path
import subprocess

from PIL import Image, ImageDraw, ImageFont


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--models", type=Path, required=True)
    parser.add_argument("--engine", type=Path, default=Path("build/alt-trans-engine"))
    args = parser.parse_args()
    engine = args.engine.resolve()

    def call(data: bytes, kind: str, target: str | None = None, *,
             all_text: bool = False, models: Path = args.models) -> tuple[int, dict]:
        request = {"kind": kind, "data": base64.b64encode(data).decode(), "target": target, "all_text": all_text}
        completed = subprocess.run([str(engine), "--models", str(models), "--worker"],
                                   input=(json.dumps(request) + "\n").encode(), capture_output=True, timeout=45,
                                   env={**os.environ, "PATH": "/nonexistent"}, check=True)
        payload = json.loads(completed.stdout)
        return (1 if "error" in payload else 0), payload

    font_path, font_index = subprocess.check_output(
        ["fc-match", "-f", "%{file}\n%{index}", "Noto Sans CJK SC"], text=True,
    ).splitlines()
    font = ImageFont.truetype(font_path, 48, index=int(font_index))

    def run(text: str, target: str | None = None) -> tuple[int, dict]:
        image = Image.new("RGB", (1080, 180), "white")
        ImageDraw.Draw(image).text((28, 35), text, fill="black", font=font)
        with io.BytesIO() as png:
            image.save(png, format="PNG")
            return call(png.getvalue(), "png", target)

    english = "The library is closed on Sunday."
    code, result = run(english, "zh-Hans")
    assert code == 0 and result["text"] == english, result
    assert all(word in result["translation"] for word in ("图书馆", "周日")), result
    print(f"{result['text']} → {result['translation']}")

    code, result = run("我今天要去图书馆。", "en")
    assert code == 0 and "图书馆" in result["text"].replace(" ", ""), result
    assert all(word in result["translation"].lower() for word in ("library", "today")), result
    print(f"{result['text']} → {result['translation']}")

    code, result = run(english)
    assert code == 0 and result["text"] == english and result["blocks"][0]["text"] == english, result
    code, result = run("", "en")
    assert code != 0 and "未识别到文字" in result.get("error", "") and "translation" not in result, result
    print("OCR-only and empty-selection cases passed")

    image = Image.new("RGB", (1100, 480), "#eeece6")
    draw = ImageDraw.Draw(image)
    thread_font = ImageFont.truetype(font_path, 27, index=int(font_index))
    comments = [(55, 50, english), (130, 155, "The children are reading in the garden."),
                (200, 265, "The train leaves at nine in the morning."), (55, 390, "The bookstore is open on Monday.")]
    chrome_font = ImageFont.truetype(font_path, 16, index=int(font_index))
    for index, (x, y, comment) in enumerate(comments):
        draw.text((x, y - 24), f"reply_user{index} · 7 hr. ago", fill="#626262", font=chrome_font)
        draw.text((x, y), comment, fill="#202020", font=thread_font)
        draw.text((x, y + 44), "09 OBR QRH DRE    Reply    Share", fill="#626262", font=chrome_font)
    with io.BytesIO() as png:
        image.save(png, format="PNG")
        status, thread = call(png.getvalue(), "png", "zh-Hans")
        assert not status, thread
    blocks = thread["blocks"]
    assert len(blocks) == len(comments), blocks
    for block, (x, y, comment), expected in zip(blocks, comments, ("图书馆", "花园", "火车", "书店")):
        assert block["text"] == comment and expected in block["translation"], block
        assert abs(block["x"] - x) < 15 and abs(block["y"] - y) < 25, block
    print("Indented thread: four text positions preserved; usernames and toolbars left untranslated")

    def reuse_blocks(target: str, all_text: bool = False) -> dict:
        status, reply = call(json.dumps(thread["raw_blocks"]).encode(), "blocks", target, all_text=all_text)
        assert not status, reply
        return reply

    expanded = reuse_blocks("zh-Hans", all_text=True)
    assert len(expanded["blocks"]) > len(blocks) and "Reply" in expanded["text"], expanded
    assert all((block["x"], block["y"]) in {(b["x"], b["y"]) for b in expanded["blocks"]} for block in blocks)
    english_target = reuse_blocks("en")
    assert english_target["translation"] == thread["text"], english_target
    print("Cached OCR: switching scope and target preserves geometry without Tesseract on PATH")

    def run_text(text: str, target: str, models: Path = args.models) -> str:
        status, payload = call(text.encode(), "text", target, models=models)
        assert not status and payload["text"] == text, payload
        return payload["translation"]

    chinese = "你觉得我们这些普通人怎么会被边缘模型隔绝？"
    specs = "RTX 4090, 7900x, 64GB ddr5 公羊, 4TB SSD"
    mixed = f"{chinese}\n\n{specs}\n\n{english}"
    translated = run_text(mixed, "zh-Hans")
    assert translated.startswith(f"{chinese}\n\n{specs}\n\n") and "图书馆" in translated, translated

    translated = run_text(f"{english}\n\n我今天要去图书馆。", "en")
    assert translated.startswith(f"{english}\n\n") and "today" in translated, translated

    no_models = Path("/nonexistent/alt-trans-test-models")
    assert run_text(f"{chinese}\n\n{specs}", "zh-Hans", no_models) == f"{chinese}\n\n{specs}"
    assert run_text(english, "en", no_models) == english
    print("Mixed-language and target-language passthrough cases passed without Tesseract on PATH")

    terms = ("RTX 4090", "Qwen3.8", "https://example.com/docs/v2.1", "`ollama run qwen3:8b`")
    technical = f"I have an {terms[0]}. {terms[1]} can run locally. See {terms[2]} and run {terms[3]}."
    translated = run_text(technical, "zh-Hans")
    assert all(term in translated for term in terms), translated
    print("GPU model, version, URL and inline shell command preserved exactly")


if __name__ == "__main__":
    main()
