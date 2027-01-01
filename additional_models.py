# SPDX-License-Identifier: AGPL-3.0-only
"""Explicit registry of extra world-object model families.

Imported by the build tool; no runtime DMI scan or broad wildcard match.
"""
from functools import lru_cache
import importlib

MODULES = ('portable_item_meshes', 'folder_meshes', 'equipment_meshes', 'consumable_meshes', 'utility_meshes', 'power_cell_meshes', 'wooden_barricade_meshes')
PORTABLE_ITEM = 68


@lru_cache(maxsize=1)
def modules():
    return tuple(importlib.import_module(name) for name in MODULES)


@lru_cache(maxsize=1)
def owners():
    styles = {}
    for module in modules():
        for style in module.STYLES:
            if style in styles:
                raise ValueError(f'Duplicate additional model style {style}')
            styles[style] = module
    return styles


def items():
    rows = {}
    for module in modules():
        for path, row in module.items().items():
            if path in rows:
                raise ValueError(f'Duplicate additional model type {path}')
            if not path.startswith('/obj/item/'):
                raise ValueError(f'Additional item is not a world item: {path}')
            rows[path] = row
    return rows


def recipe(path, icon, state):
    found = None
    for module in modules():
        style = module.recipe(path, icon, state)
        if style:
            if style not in owners() or owners()[style] != module or found:
                raise ValueError(f'Conflicting or unregistered model style {style} at {path}')
            found = style
    return found


def kind(style, fallback):
    module = owners().get(style)
    if module is None:
        return fallback
    kinds = getattr(module, 'kinds', None)
    return kinds().get(style, PORTABLE_ITEM) if kinds else PORTABLE_ITEM


def build(mesh, style, state, direction):
    return owners()[style].build(mesh, style, state, direction)


def variants(style, initial, states):
    module = owners().get(style)
    if module is None:
        return
    extra = getattr(module, 'variants', None)
    if extra:
        seen = {initial}
        for state, opened in extra(style, initial, states):
            if state in states and state not in seen:
                seen.add(state)
                yield state, opened
