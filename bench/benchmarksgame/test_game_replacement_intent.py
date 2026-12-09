#!/usr/bin/env python3
"""AI-authored replacement-intent shape controls; no process or artifact access."""
from copy import deepcopy

from game_replacement_intent import verify_replacement

BASE = '/fictional/store/'
OLD, NEW, REPLICA = BASE+'previous', BASE+'different', BASE+'other'


def intent(root, digest):
    return {'scope':'fictional', 'root':root, 'cwd':'/fictional/work',
            'argv':['/fictional/python','/fictional/launch',root,'--measure'],
            'env':{'HOME':root+'/home','TMPDIR':root+'/tmp','XDG_CACHE_HOME':root+'/cache'},
            'root_before':{'manifest.json':'a'*64,'preparation.json':digest},
            'pins':{'/fictional/launch':'b'*64}}


def reject(old,new,replica,preparation):
    try:
        verify_replacement(old,new,replica,preparation)
    except ValueError:
        return
    raise AssertionError('accepted a changed or malformed replacement intent')


def main():
    old, new, replica = intent(OLD,'1'*64), intent(NEW,'2'*64), intent(REPLICA,'3'*64)
    if verify_replacement(old,new,replica,'2'*64) != {'primary':new,'replica':replica}:
        raise AssertionError('valid relocated intent rejected')
    for plan in (old,new):
        plan['env']['AUDIT_NOTE'] = OLD+'/unchanged'
        plan['argv'].insert(2,OLD+'/unchanged')
    verify_replacement(old,new,replica,'2'*64)
    reject(old,{**new,'env':{**new['env'],'AUDIT_NOTE':NEW+'/unchanged'}},replica,'2'*64)
    reject(old,{**new,'argv':[x.replace(OLD,NEW) for x in new['argv']]},replica,'2'*64)
    for key, value in (
            ('root',OLD), ('root',REPLICA), ('root','/other/store/different'),
            ('root',BASE+'x/../different'), ('root',NEW+'/'), ('scope','different'),
            ('cwd',NEW), ('argv',new['argv']+['--resume']),
            ('env',{**new['env'],'BENDER_JIT':'on'}),
            ('root_before',{**new['root_before'],'manifest.json':'f'*64}),
            ('pins',{NEW+'/home':'b'*64})):
        reject(old,{**new,key:value},replica,'2'*64)
    for digest in ('1'*64,'3'*64,'not-a-digest','4'*64,None):
        reject(old,new,replica,digest)
    changed = deepcopy(replica)
    changed['root_before']['manifest.json'] = 'f'*64
    reject(old,new,changed,'2'*64)
    print('Game replacement intent: exact relocation and 19 refusal controls')


if __name__ == '__main__':
    main()
