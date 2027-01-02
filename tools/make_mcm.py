#!/usr/bin/env python3
# The one list of the settings in the in-game menu. Writes data_mcm/DeliriumFNV.json (the MCM Extender menu) and src/settings.inc (names, defaults and comments for the plugin,
# which writes Data\Config\DeliriumFNV.ini from them). Run it after changing the list; tools/settings_test.cpp checks the result.
# The menu format: https://github.com/Stentorious/MCMExtender/wiki/JSON-Structure-Guide (at most 10 pages of 36 lines; no % | or leading $ in the texts).
import json, os
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
def on(key, d, title, text): return dict(key=key, d=d, title=title, text=text, kind='on')
def num(key, d, lo, hi, step, title, text): return dict(key=key, d=d, lo=lo, hi=hi, step=step, title=title, text=text, kind='num')
H = lambda t: dict(kind='head', title=t)
CH = ' 0 = never, 1 = always.'
PAGES = [
 ('General', [
  on('General:Enabled', 1, 'Delirium ragdolls', 'Off = every death is left to the normal game. If the game was started with this off, it only comes back on after a restart.'),
  num('General:MaxActors', 4, 1, 8, 1, 'Active ragdolls at once', 'How many bodies are simulated at the same time. Lower = faster in big fights.'),
  num('General:SimSeconds', 10, 3, 30, 1, 'Longest time active (seconds)', 'A body that has not come to rest by then is given back to the game.'),
  H('Who gets it'),
  on('Actors:Creatures', 1, 'Ghouls and other humanoid creatures', 'Creatures with a human-like skeleton. Off = people only.'),
  on('Actors:LargeActors', 1, 'Super mutants', 'Creatures much bigger than a person.'),
  on('Reactions:PlayerDeath', 1, 'Your own death', 'Your body gets it too when you die.'),
  on('Reactions:PlayerDeathCam', 1, 'Third person when you die', 'Switches the camera at once so you can see it.'),
  on('Reactions:Knockdown', 1, 'Living people who are knocked down', 'Explosions and knockdowns, until they get back up.'),
  on('Reactions:Unconscious', 1, 'Unconscious people', 'People and companions who are knocked out.'),
  H('Around the living'),
  on('Drive:MakeWay', 1, 'Living characters push ragdolls aside', 'You and NPCs shove an active ragdoll out of the way and are never blocked by it. Off = they pass through each other.'),
  on('Living:Flinch', 1, 'Flinch when hit', 'A hit knocks a living NPC\'s upper body back for a moment.'),
  on('Living:HoldWound', 1, 'Badly hurt people hold their wound', 'Below half health they hunch over, with a free hand on the wound if the weapon leaves them one.'),
  num('Living:FlinchDegrees', 22, 5, 45, 1, 'Flinch size (degrees)', 'How far a hit bends the back and neck at most.')]),
 ('Staggering', [
  num('Reactions:Strength', 1.5, 0.5, 2.5, 0.1, 'Reaction strength', 'How much a dying body acts up: arching, twisting, struggling. 1 = calm, 1.5 = default, 2 = a lot.'),
  on('General:BalanceWhenDying', 1, 'Stagger before falling', 'A dying body fights to stay on its feet. Off = it drops at once.'),
  num('General:BalanceSeconds', 1.6, 0.2, 6, 0.1, 'Time on their feet (seconds)', 'How long they fight to stay up. It varies by about a third from death to death.'),
  num('General:BalanceFallSeconds', 0.6, 0.1, 3, 0.1, 'Time to go limp (seconds)', 'How long the strength takes to leave them after that.'),
  num('Drive:HoldUp', 0.6, 0, 1.5, 0.1, 'Help staying up', 'Lifts and steadies a staggering body. 0 = none, 0.6 = default, 1.5 = most.'),
  num('General:StumbleSpeed', 1.8, 0.5, 4, 0.1, 'Stumble speed (metres a second)', 'The fastest a staggering body is pushed along. Above about 2.5 it mostly just falls over.'),
  num('Reactions:HeavyKick', 7, 0, 20, 0.5, 'Heavy hit limit', 'A shot that kicks harder than this knocks a person straight off their feet. Lower = more guns do it. 0 = never.'),
  on('Reactions:RunDirection', 1, 'Running direction matters', 'Shot while running at the shooter: stopped in their tracks. Shot while running away: they keep going and stumble forward.'),
  num('Reactions:TripChance', 0.8, 0, 1, 0.05, 'Chance to trip when killed running', 'They stumble on and tumble over.' + CH),
  H('Time on their feet by hit (1 = normal)'),
  num('General:HeadHitBalance', 0.4, 0, 2, 0.1, 'Head', 'Multiplies the time on their feet after a head shot. 0 = drop at once.'),
  num('General:TorsoHitBalance', 1, 0, 2, 0.1, 'Chest', 'Multiplies the time on their feet after a chest hit.'),
  num('General:PelvisHitBalance', 0.8, 0, 2, 0.1, 'Hips', 'Multiplies the time on their feet after a hip hit.'),
  num('General:LegHitBalance', 0.7, 0, 2, 0.1, 'Legs', 'Multiplies the time on their feet after a leg hit.'),
  num('General:ArmHitBalance', 1.3, 0, 2, 0.1, 'Arms', 'Multiplies the time on their feet after an arm hit.')]),
 ('Wounds and last moments', [
  on('Reactions:GutCurl', 1, 'Gut shots', 'Shot in the gut: they hold their belly and curl up in pain.'),
  num('Reactions:GutCurlChance', 0.9, 0, 1, 0.05, 'Gut shot chance', 'How often a gut shot does that.' + CH),
  num('Reactions:GutCurlSeconds', 5, 1, 15, 0.5, 'Time curled up (seconds)', 'How long they lie curled up before they go limp.'),
  H('Going down'),
  num('Reactions:KneesChance', 0.25, 0, 1, 0.05, 'Drop to the knees', 'Chance to fall to their knees first.' + CH),
  num('Reactions:GrabChance', 0.6, 0, 1, 0.05, 'Hold on to a wall', 'Chance to reach for a wall that is close by.' + CH),
  H('On the floor'),
  num('Reactions:ThroesChance', 0.65, 0, 1, 0.05, 'Struggle on the floor', 'Chance to writhe, kick or curl up before lying still.' + CH),
  num('Reactions:ThroesSeconds', 2.5, 0.5, 10, 0.5, 'Time struggling (seconds)', 'About how long that lasts.'),
  num('Reactions:CrawlChance', 0.15, 0, 1, 0.05, 'Crawl', 'Chance to crawl a little instead.' + CH),
  H('Head shot off'),
  num('Reactions:HeadlessChance', 1, 0, 1, 0.05, 'Stay up without a head', 'Chance that the body stands for a moment before it crumples.' + CH),
  num('Reactions:HeadlessSeconds', 0.8, 0.1, 3, 0.1, 'Time without a head (seconds)', 'About how long it stands.')]),
 ('Fire, blasts and water', [
  on('Reactions:Burn', 1, 'Burning', 'People who burn to death stagger with their arms flailing, then writhe.'),
  num('Reactions:BurnBalanceSeconds', 1.2, 0, 5, 0.1, 'Burning: time on their feet (seconds)', 'How long they stagger.'),
  num('Reactions:BurnFlailSeconds', 4, 0.5, 10, 0.5, 'Burning: time writhing (seconds)', 'How long they writhe after that.'),
  on('Reactions:Explosion', 1, 'Thrown by a blast', 'Bodies thrown by explosions flail in the air.'),
  num('Reactions:ExplosionSeconds', 1.6, 0.5, 5, 0.1, 'Blast: time flailing (seconds)', 'How long they flail.'),
  on('Reactions:Fall', 1, 'Long falls', 'Arms flail on the way down, and some brace for the landing.'),
  on('Reactions:Drown', 1, 'Dying in deep water', 'They struggle for a while, then sink.'),
  num('Reactions:DrownSeconds', 6, 1, 15, 0.5, 'Water: time struggling (seconds)', 'How long they struggle.')]),
 ('Force', [
  H('How hard things are thrown (1 = vanilla)'),
  num('GameSettings:ExplosionForce', 3, 0.5, 6, 0.25, 'Explosion force', 'How hard blasts throw bodies and loose objects, everywhere in the game. 3 = default, 1 = normal game. Lower it if blasts throw bodies too far.'),
  num('GameSettings:ExplosionForceAngular', 1, 0, 4, 0.25, 'Explosion spin', 'How much blasts spin what they throw.'),
  num('GameSettings:ProjectileForce', 1, 0, 4, 0.25, 'Bullet force', 'The push a bullet gives a body.'),
  num('GameSettings:GrabStrength', 1, 0.5, 10, 0.5, 'Grab strength', 'How heavy a thing you can pick up with the grab key.'),
  H('Death kick (1 = vanilla)'),
  num('Impulse:All', 1, 0, 3, 0.1, 'All deaths', 'Multiplies every kick below.'),
  num('Impulse:Bullet', 1, 0, 3, 0.1, 'Bullets', 'The kick a killing shot gives.'),
  num('Impulse:Melee', 1, 0, 3, 0.1, 'Melee', 'The kick a killing blow gives.'),
  num('Impulse:Explosion', 1, 0, 3, 0.1, 'Explosions', 'The kick a killing blast gives, on top of the explosion force above.'),
  num('Impulse:Momentum', 1, 0, 1, 0.1, 'Keep running speed', 'How much of their speed people keep when killed while running. 0 = none, 1 = all.'),
  H('Limits'),
  num('Impulse:BulletMaxSpeed', 6, 0, 20, 0.5, 'Fastest after a shot (metres a second)', 'Nothing but a blast throws a body faster than this. 0 = no limit.'),
  num('Impulse:MaxLaunchSpeed', 35, 5, 60, 1, 'Fastest at all (metres a second)', 'The limit for blasts too. Lower it if blasts throw bodies too far.'),
  num('Shooting:Shake', 5, 0, 15, 0.5, 'Rapid fire shake', 'How much rapid fire jerks a body that is still on its feet. 0 = off.')]),
 ('Faces', [
  on('Face:DeathFaces', 1, 'Death faces', 'Dying people show pain, then their face goes slack.'),
  num('Face:Strength', 1, 0.1, 2, 0.1, 'Strength', '0.5 = subtle, 1 = normal, 1.5 = strong.'),
  num('Face:EyesClosedChance', 0.25, 0, 1, 0.05, 'Die with their eyes shut', 'The others keep them half open.' + CH)]),
 ('Performance and log', [
  num('Performance:SimRate', 60, 20, 120, 10, 'Physics steps a second', 'Lower = faster but rougher.'),
  num('Performance:MaxDistance', 4000, 500, 10000, 250, 'Distance', 'Deaths farther from you than this are left to the game. 70 = about 1 metre.'),
  num('Performance:MinFps', 25, 0, 60, 5, 'Lowest frame rate', 'Below this, new deaths are left to the game. 0 = no limit.'),
  num('Performance:FrameBudgetMs', 4, 1, 10, 0.5, 'Time a frame (milliseconds)', 'The most the mod aims to use. Over it, the physics slow down first.'),
  on('Performance:Lod', 1, 'Simpler physics far away', 'Bodies far from you get fewer steps a second.'),
  H('Log'),
  on('General:DetailedLog', 0, 'Detailed log', 'Writes much more to DeliriumFNV.log. Only needed when asked for.')]),
]
g = lambda x: '%g' % x
def option(o):
    if o['kind'] == 'head': return dict(type=0, enable=1, title=o['title'])
    r = dict(type=4 if o['kind'] == 'on' else 2.5, enable=1, title=o['title'], mouse=o['text'], vars=[dict(configINI=o['key'], default=o['d'])])
    if o['kind'] == 'num': r['scale'] = dict(valueDecimal=len(g(o['step']).partition('.')[2]), valueIncrement=o['step'], valueMin=o['lo'], valueMax=o['hi'])
    return r
def build():
    menu = dict(modName='DeliriumFNV', displayName='DeliriumFNV', saveFile='DeliriumFNV.ini', minMCMVersion=1.0, requirements=[dict(type='file', file='NVSE/Plugins/DeliriumFNV.dll')],
        submenus={str(i + 1): dict(columns=1, enable=1, listTitle=t, pageTitle=t, options={str(k + 1): option(o) for k, o in enumerate(os_)}) for i, (t, os_) in enumerate(PAGES)})
    seen = set(); inc = ['// Written by tools/make_mcm.py: change the list there. Section, key, default, comment.']
    for t, os_ in PAGES:
        assert len(os_) <= 36
        for o in os_:
            assert not set(o['title'] + o.get('text', '')) & set('%|$"\\')
            if o['kind'] == 'head': continue
            s, k = o['key'].split(':'); assert o['key'] not in seen, o['key']; seen.add(o['key'])
            if o['kind'] == 'num': assert o['lo'] <= o['d'] <= o['hi'], o['key']
            inc.append('{ "%s", "%s", "%s", "%s: %s%s" },' % (s, k, g(o['d']), o['title'], o['text'], ' (0 or 1)' if o['kind'] == 'on' else ' (%s to %s)' % (g(o['lo']), g(o['hi']))))
    assert len(PAGES) <= 10
    return json.dumps(menu, indent='\t') + '\n', '\n'.join(inc) + '\n', seen
if __name__ == '__main__':
    j, i, seen = build(); os.makedirs(os.path.join(ROOT, 'data_mcm'), exist_ok=True)
    open(os.path.join(ROOT, 'data_mcm', 'DeliriumFNV.json'), 'w').write(j); open(os.path.join(ROOT, 'src', 'settings.inc'), 'w').write(i); print(len(seen), 'settings')
