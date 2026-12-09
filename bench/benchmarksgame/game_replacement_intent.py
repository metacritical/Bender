"""AI-authored check for an independently pinned replacement Game preparation.

This is a read-only comparison, not a launcher or receipt authenticity proof.
The two intents and the preparation hashes must be anchored independently.
"""
from pathlib import Path
import re

from game_receipt_audit import equals, need


def verify_replacement(old, new, replica, preparation_sha):
    roots = tuple(intent.get('root') for intent in (old,new,replica))
    need(all(isinstance(r,str) and Path(r).is_absolute() and str(Path(r)) == r
             and '..' not in Path(r).parts for r in roots), 'invalid review root')
    need(len(set(roots)) == 3 and len({Path(r).parent for r in roots}) == 1,
         'reuse or relocation outside the reviewed preparation store')
    # Only fields that legitimately embed absolute preparation paths may vary.
    # Do not relocate arbitrary strings in process metadata or artifact pins.
    argv, env = old.get('argv'), old.get('env')
    leaves = {'HOME':'home', 'TMPDIR':'tmp', 'XDG_CACHE_HOME':'cache'}
    need(isinstance(argv,list) and argv[-2:] == [roots[0],'--measure']
         and isinstance(env,dict) and all(env.get(k) == roots[0]+'/'+v for k,v in leaves.items()),
         'old intent lacks the reviewed root argument or environment paths')
    need(all(isinstance(intent.get('root_before'),dict) and
             intent['root_before'].keys() == {'manifest.json','preparation.json'}
             for intent in (old,new,replica)), 'invalid intent digest schema')
    expected = {**old, 'root':roots[1], 'argv':[*argv[:-2],roots[1],'--measure'],
                'env':{**env,**{k:roots[1]+'/'+v for k,v in leaves.items()}},
                'root_before':{**old['root_before'], 'preparation.json':preparation_sha}}
    need(isinstance(preparation_sha,str) and re.fullmatch('[0-9a-f]{64}',preparation_sha) is not None
         and preparation_sha not in (old['root_before']['preparation.json'],
                                     replica['root_before']['preparation.json']),
         'replacement requires its own preparation digest')
    need(equals(expected,new), 'replacement intent changed outside reviewed relocation')
    need(replica['root_before']['manifest.json'] == new['root_before']['manifest.json'],
         'replacement and replica build manifest differ')
    return {'primary':new,'replica':replica}
