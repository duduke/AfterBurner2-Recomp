#!/usr/bin/env python3
"""Join sprite observations to extracted references for replacement-art review."""

import argparse
from collections import defaultdict
import csv
from html import escape
import json
from pathlib import Path
import re

from extract_sprites import ROOT


FIELDS = ['frame', 'palette', 'width', 'height', 'first_seen_frame']


def load_frames(mapping):
    document = json.loads(mapping.read_text())
    if document.get('schema') != 'ab2-sprite-extraction-v1':
        raise ValueError('expected an ab2-sprite-extraction-v1 mapping')
    frames = {}
    for frame in document['frames']:
        identity = frame['id']
        if not re.fullmatch(r'sub_[0-9a-f]{6}', identity) or identity in frames:
            raise ValueError(f'invalid or duplicate sprite identity: {identity}')
        if int(identity[4:], 16) != int(frame['frame_address'], 16):
            raise ValueError(f'address disagrees with identity: {identity}')
        frames[identity] = frame
    return frames


def read_observations(logs, frames):
    observations = defaultdict(dict)
    unmatched = []
    for log in logs:
        with log.open(newline='') as source:
            rows = csv.DictReader(source)
            if rows.fieldnames != FIELDS:
                raise ValueError(f'{log}: expected the game sprite log CSV header')
            for row in rows:
                try:
                    address = int(row['frame'], 16)
                    palette, width, height, seen = (int(row[key]) for key in FIELDS[1:])
                    if None in row or not (0 < address <= 0xffffff and 0 <= palette <= 255 and
                                          width > 0 and height > 0 and seen >= 0):
                        raise ValueError('invalid observation')
                except (TypeError, ValueError) as error:
                    raise ValueError(f'{log}:{rows.line_num}: {error}') from error
                identity = f'sub_{address:06x}'
                frame = frames.get(identity)
                if frame is None or (width, height) != (frame['width'], frame['height']):
                    unmatched.append(dict(log=log.name, line=rows.line_num, **row))
                    continue
                key = (log.name, palette)
                observations[identity][key] = min(seen, observations[identity].get(key, seen))
    return observations, unmatched


def prepare(mapping, logs, selected, output):
    frames = load_frames(mapping)
    observations, unmatched = read_observations(logs, frames)
    if not observations:
        raise ValueError('no observations matched the mapping')
    missing = set(selected) - observations.keys()
    if missing:
        raise ValueError('selected IDs were not observed: ' + ', '.join(sorted(missing)))

    directory = mapping.parent.resolve()
    entries = []
    for identity, seen in sorted(observations.items()):
        frame = frames[identity]
        source = (directory / frame['image']).resolve()
        if not source.is_relative_to(directory) or not source.is_file():
            raise ValueError(f'missing or external reference for {identity}')
        entries.append((source, dict(
            id=identity, frame_address=frame['frame_address'], width=frame['width'], height=frame['height'],
            reference=f'references/{identity}.png', lod_candidates=frame['lod_candidates'],
            observations=[dict(log=log, palette=palette, first_seen_frame=first)
                          for (log, palette), first in sorted(seen.items())])))

    output.mkdir(parents=True, exist_ok=False)
    (output / 'references').mkdir()
    catalogue = [entry for _, entry in entries]
    for source, entry in entries:
        (output / entry['reference']).write_bytes(source.read_bytes())
    (output / 'catalog.json').write_text(json.dumps(dict(
        schema='ab2-sprite-review-v1', frames=catalogue, unmatched_observations=unmatched), indent=2) + '\n')
    html = ['<!doctype html><html lang="en"><meta charset="utf-8"><title>Sprite replacement references</title>',
            '<style>body{background:#17212b;color:#edf2f7;font:16px system-ui;margin:24px}'
            'main{display:grid;grid-template-columns:repeat(auto-fill,minmax(220px,1fr));gap:12px}'
            'article{background:#233241;padding:12px;overflow-wrap:anywhere}'
            'img{width:100%;height:126px;object-fit:contain;image-rendering:pixelated}</style>',
            '<h1>Sprite replacement references</h1>',
            '<p>Grayscale ROM pens. Observations record sprite descriptors. Confirm object identity in flight before authoring.</p>',
            f'<p>{len(entries)} frame IDs · {len(unmatched)} unmatched observations</p><main>']
    for entry in catalogue:
        detail = '<br>'.join(f"{escape(o['log'])} · palette {o['palette']:02X} · frame {o['first_seen_frame']}"
                             for o in entry['observations'])
        html.append(f"<article><img loading='lazy' src='{entry['reference']}' alt=''>"
                    f"<h2>{entry['id']}</h2><p>{entry['width']} × {entry['height']}<br>{detail}</p></article>")
    (output / 'review.html').write_text('\n'.join(html + ['</main></html>']) + '\n')
    if selected:
        draft = dict(sprites=[dict(frame=identity, asset=f'art/sprites/{identity}.png', palette='auto',
                                  own_colors=False, lods=False, fit='contain') for identity in dict.fromkeys(selected)])
        (output / 'sprites.draft.json').write_text(json.dumps(draft, indent=2) + '\n')
    return len(entries), len(unmatched)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--mapping', type=Path, default=ROOT / 'build/sprites/mapping.json')
    parser.add_argument('--log', action='append', type=Path, required=True)
    parser.add_argument('--select', action='append', default=[], metavar='SUB_ID')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    output = args.output.resolve()
    if not output.is_relative_to((ROOT / 'build').resolve()):
        parser.error('--output must be inside build/ (ROM-derived references)')
    if len({log.name for log in args.log}) != len(args.log):
        parser.error('use a distinct filename for each input log')
    try:
        count, unmatched = prepare(args.mapping, args.log, args.select, output)
    except (ValueError, OSError, KeyError, TypeError) as error:
        parser.exit(1, f'prepare_sprite_review: {error}\n')
    print(f'Sprite review: {count} frame IDs, {unmatched} unmatched observations. {output / "review.html"}')


if __name__ == '__main__':
    main()
