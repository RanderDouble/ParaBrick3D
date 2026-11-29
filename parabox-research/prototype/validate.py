#!/usr/bin/env python3
"""Validate the draft schema and cross-reference constraints."""
import json
from pathlib import Path
from jsonschema import Draft202012Validator

root = Path(__file__).resolve().parent
schema = json.loads((root / 'levels.schema.json').read_text())
Draft202012Validator.check_schema(schema)
validator = Draft202012Validator(schema)
paths = sorted(root.glob('l[0-9][0-9]-*.json'))
assert len(paths) == 8
for path in paths:
    level = json.loads(path.read_text())
    validator.validate(level)
    grid = level['grid']
    rooms = {room['id']: room for room in grid['rooms']}
    boxes = {box['id']: box for box in grid['boxes']}
    assert level['id'] == path.stem
    assert len(rooms) == len(grid['rooms']) and len(boxes) == len(grid['boxes'])
    assert grid['root_room'] in rooms
    assert all(rows and len({len(row) for row in rows}) == 1 for rows in (r['rows'] for r in rooms.values()))
    starts = [name for name, r in rooms.items() for row in r['rows'] for c in row if c == '@']
    assert starts == [grid['root_room']]
    markers = {(name, x, y) for name, r in rooms.items() for y, row in enumerate(r['rows']) for x, c in enumerate(row) if c == 'B'}
    assert markers == {(b['room'], b['at']['x'], b['at']['y']) for b in boxes.values()}
    assert len(markers) == len(boxes)
    assert all(b['interior_room'] in rooms for b in boxes.values())
    for room in rooms.values():
        exit_box = room['exit_box']
        if exit_box is not None:
            assert exit_box in boxes and boxes[exit_box]['interior_room'] == room['id']
    assert rooms[grid['root_room']]['exit_box'] is None
    print('OK', path.name)
