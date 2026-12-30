"""Verify the optional 26.60 spawn search with synthetic terrain."""
import sys, tempfile, unittest
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
import select_spawn as sp

class LocalSpawn(unittest.TestCase):
    def test_thin_snow_requires_support_and_clearance(self):
        col=[0]*576
        col[164:166]=[4,146]
        self.assertFalse(sp._clear(col,100))
        self.assertTrue(sp._clear(col,100,True))
        for ground, cover, head in [(0,146,0),(4,147,0),(4,146,4),(4,8,0)]:
            col[164:167]=[ground,cover,head]
            self.assertFalse(sp._clear(col,100,True))

    def test_reuses_one_negative_chunk_and_requires_exact_surface(self):
        columns=[[0]*576 for _ in range(256)]
        for c in columns:
            c[164:166]=[4,146]
        base=dict(biome=7,height=100,wetland=0,water=0,lava=0,rock=0,stone=0,
                  cliffLow=-32768,drip=0,giant=0,volcanic=0,lake=0,river=0)
        checked=[]
        chunks=[]
        def query(items):
            if isinstance(items[0],list):
                checked.append(len(items))
                return [dict(base,water=water if i==80 else 0) for i in range(len(items))]
            if 'cx' in items[0]:
                chunks.extend((i['cx'],i['cz']) for i in items)
            return [base]*len(items)
        with tempfile.TemporaryDirectory() as root, patch.object(sp,'columns',return_value=columns):
            src=Path(root)/'fixture'
            src.write_bytes(b'{}')
            for water in [100,0]:
                result=sp._verify(src,src,query,None,576,[(-8,-8,base)],scan=True)
                if water:
                    self.assertIsNone(result)
                else:
                    self.assertEqual(result['spawn']['y'],102)
                    self.assertEqual(result['checkedColumns'],81)
        self.assertEqual(chunks,[(-1,-1)]*2)
        self.assertTrue(checked and all(n==81 for n in checked))

if __name__=='__main__': unittest.main()
