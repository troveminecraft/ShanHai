import sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from build_streaming_seed import first_habitat

class LandmarkTest(unittest.TestCase):
    def test_order_threshold_and_stop(self):
        # First centre fails, second has just six usable samples, third has seven.
        samples=iter([0]+[1]*6+[0]*3+[1]*7+[0]*2)
        def query(points):
            return [dict(height=120,lake=not next(samples),stone=False,volcanic=False) for _ in points]
        self.assertEqual(first_habitat([[0,0],[1,1],[2,2],[3,3]],query),[2,2])
        self.assertIsNone(next(samples,None))

    def test_no_match(self):
        self.assertIsNone(first_habitat([[1,1]], lambda _: [dict(height=90)]))

if __name__=='__main__':unittest.main()
