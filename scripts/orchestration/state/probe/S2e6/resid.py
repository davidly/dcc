import json,glob,collections,sys
d=sys.argv[1]
apps=collections.defaultdict(collections.Counter)
for f in glob.glob(d+'/*CENSUS.json'):
    for cell,files in json.load(open(f))['per_cell'].items():
        for app,v in files.items():
            for k,n in v.items():
                if k.startswith(('M1.rewrite.struct','M1.rewrite.pointer.struct','M1.rewrite.volatile.struct','M1.rewrite_site.struct','M1.rewrite_site.pointer.struct','S2e6.id_')):
                    apps[(cell.split('|')[0],app)][k]+=n
rows=[]
for (cell,app),c in sorted(apps.items()):
    if c['M1.rewrite.struct'] or c['M1.rewrite.pointer.struct']:
        rows.append((cell,app,c))
for cell,app,c in rows:
    print(cell,app,{k.replace('M1.rewrite.',''):v for k,v in c.items() if k.startswith('M1.rewrite.') and not k.startswith('M1.rewrite_site')},{k.split('.',2)[-1]:v for k,v in c.items() if k.startswith('M1.rewrite_site')})
