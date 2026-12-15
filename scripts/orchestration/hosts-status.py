#!/usr/bin/env python3
"""hosts-status.py: are the compute hosts being used? One line per host from hosts.conf.

  hosts-status.py [--clean] [--top] [--hosts mint,bee] [--stale-min 10]

Shows load per core, free or claimed (the same /tmp/dcc-claim-<host>.lock and /tmp/dcc-heavy.lock probe the splitters
use; the claim is released at once), /tmp use, and every ~/dcc-sync-orch-* scratch directory with its age, size and
whether a process still runs in or on it. The last line names the idle hosts (load per core < 0.25 and unclaimed): if
heavy work is queued while a host is listed there, the work is not reaching the splitters.
--clean removes remote scratch directories that are older than --stale-min, unused and on an unclaimed host (a failed
run leaves them behind). It never touches ~/GitHub/dcc, ~/dcc-sync, or anything but ~/dcc-sync-orch-*, and never the
local machine. --top adds the three busiest processes of each host.
"""
import argparse
import os
import re
import subprocess
import sys

import fuzzsplit as fz

PROBE = r'''
echo LOAD $(cut -d' ' -f1-3 /proc/loadavg) $(nproc)
echo TMP $(df --output=pcent /tmp | tail -1 | tr -d ' %')
echo NOW $(date +%s)
echo HOME $HOME
for d in "$HOME"/dcc-sync-orch-*; do [ -d "$d" ] && echo "DIR $d $(stat -c %Y "$d") $(du -sm "$d" 2>/dev/null | cut -f1)"; done
for p in /proc/[0-9]*; do readlink "$p/cwd" 2>/dev/null; done | grep -F dcc-sync-orch- | sort -u | sed 's/^/USE /'
ps -eo args | grep -F dcc-sync-orch- | grep -v grep | head -40 | sed 's/^/USE /'
ps -eo pcpu,etimes,args --sort=-pcpu | sed -n 2,4p | cut -c1-110 | sed 's/^/TOP /'
'''


def probe(conf):
    if conf['target'] == 'local':
        argv = ['bash', '-s']
    else:
        argv = ['ssh', '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=10', conf['target'], 'bash', '-s']
    try:
        proc = subprocess.run(argv, input=PROBE, capture_output=True, text=True, timeout=60)
    except (subprocess.TimeoutExpired, OSError):
        return None
    if proc.returncode:
        return None
    info = {'dirs': [], 'use': [], 'top': []}
    for line in proc.stdout.splitlines():
        tag, _, rest = line.partition(' ')
        if tag == 'LOAD':
            f = rest.split()
            info['load'], info['cores'] = [float(x) for x in f[:3]], int(f[3])
        elif tag == 'TMP':
            info['tmp'] = rest.strip()
        elif tag == 'NOW':
            info['now'] = int(rest)
        elif tag == 'HOME':
            info['home'] = rest.strip()
        elif tag == 'DIR':
            path, mtime, mb = rest.rsplit(' ', 2)
            info['dirs'].append((path, int(mtime), int(mb or 0)))
        elif tag == 'USE':
            info['use'].append(rest)
        elif tag == 'TOP':
            info['top'].append(rest)
    return info


def in_use(path, info):
    name = os.path.basename(path)
    return any(name in line for line in info['use'])


def clean_dir(conf, info, path):
    ok = re.fullmatch(re.escape(info['home']) + r'/dcc-sync-orch-[A-Za-z0-9._-]+', path)
    if not ok:
        return 'refused (unexpected path)'
    proc = subprocess.run(['ssh', '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=10', conf['target'], 'rm', '-rf', '--', path],
                          capture_output=True, text=True, timeout=120)
    return 'removed' if proc.returncode == 0 else 'FAILED: ' + proc.stderr.strip()[-100:]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--clean', action='store_true')
    parser.add_argument('--top', action='store_true')
    parser.add_argument('--hosts', default='')
    parser.add_argument('--stale-min', type=int, default=10)
    args = parser.parse_args()
    confs = fz.load_hosts(fz.CONF)
    if args.hosts:
        wanted = set(args.hosts.split(','))
        confs = [c for c in confs if c['name'] in wanted]
    idle = []
    print('%-6s %-6s %-17s %5s %5s  %s' % ('host', 'state', 'load 1/5/15', 'cores', '/tmp%', 'scratch dirs (age, size, use)'))
    for conf in confs:
        state, handle = fz.probe_host(conf)
        info = probe(conf)
        if info is None:
            if handle:
                handle.close()
            print('%-6s %-6s unreachable' % (conf['name'], 'down'))
            continue
        scratch = []
        for path, mtime, mb in sorted(info['dirs']):
            age = (info['now'] - mtime) // 60
            used = in_use(path, info)
            note = '%s (%dm, %dMB, %s)' % (os.path.basename(path), age, mb, 'IN USE' if used else 'idle')
            if args.clean and conf['target'] != 'local' and state == 'free' and not used and age >= args.stale_min:
                note += ' -> ' + clean_dir(conf, info, path)
            scratch.append(note)
        if handle:
            handle.close()
        load1 = info['load'][0]
        if state == 'free' and load1 / info['cores'] < 0.25:
            idle.append(conf['name'])
        print('%-6s %-6s %-17s %5d %5s  %s' % (conf['name'], state, '%.1f %.1f %.1f' % tuple(info['load']), info['cores'],
                                               info['tmp'], '; '.join(scratch) or '-'))
        if args.top:
            for line in info['top']:
                print('         top: ' + line)
    print('IDLE (unclaimed, load per core < 0.25): ' + (' '.join(idle) or 'none'))


if __name__ == '__main__':
    sys.exit(main())
