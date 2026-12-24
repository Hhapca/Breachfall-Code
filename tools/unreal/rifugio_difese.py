"""Hands the game what the two sides put up, break and go through (drawn by tools/blender/rifugio_difese.py): boards, steel, hatches, glass.

It fills the `Breach` part of /Game/Gadgets/DA_Gadgets, so every map has them. Called by build_rifugio.py after the models are in; alone:
tools/level.ps1 -Script rifugio_difese.py (the models must have been imported once).
"""
import unreal

GAME = '/Game/Rifugio'
LIBRARY = '/Game/Gadgets/DA_Gadgets'


def load(path):
    asset = unreal.load_asset(path)
    if asset is None:
        raise RuntimeError('missing: ' + path)
    return asset


def hand_over(log):
    lib = load(LIBRARY)
    m = lambda name: load('%s/Modelli/%s' % (GAME, name))
    w = lambda name: load('%s/Materials/Modelli/MI_M_%s' % (GAME, name))
    values = {
        'steel_plate': m('Rinforzo_Piastra'), 'steel_leaf': m('Botola_Piastra'), 'steel_bar': m('Rinforzo_Traversa'), 'steel_prop': m('Rinforzo_Puntone'),
        'hatch_above': m('Botola_Ferri_Sopra'), 'hatch_below': m('Botola_Ferri_Sotto'),
        'board': m('Asse'), 'board_nails': m('Chiodo'), 'board_iron': m('Staffa'), 'board_pieces': [m('Asse_Rotta_%d' % k) for k in range(4)],
        'board_wood': w('tavola'), 'board_dark': w('tavola_scura'), 'board_broken': w('tavola_rotta'), 'hatch_wood': w('botola'),
        'steel_paint': load(GAME + '/Materials/Vernici/MI_P_blindato'),
        'glass_teeth': [m('Vetro_Denti_%d' % k) for k in range(3)], 'glass_pieces': [m('Vetro_Scheggia_%d' % k) for k in range(4)],
    }
    broken = unreal.load_asset(GAME + '/Materials/M_BF_Glass_Broken')
    if broken:
        values['glass_broken'] = broken
    for key, value in values.items():
        lib.set_editor_property(key, value)
    unreal.EditorAssetLibrary.save_loaded_asset(lib)
    log('%d things for barricades, steel, hatches and glass handed to the game' % len(values))


if __name__ != 'rifugio_difese':
    import os
    import sys
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import build_test_range as R
    R.run(lambda: hand_over(R.log))
