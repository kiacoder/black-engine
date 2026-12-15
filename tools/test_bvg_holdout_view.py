import tempfile,unittest,csv
from pathlib import Path
import numpy as np
from bvg_holdout_view import check_pose,VIEWS,timing
from bvg_holdout_surface_rank import stratify

class HoldoutTests(unittest.TestCase):
    def test_known_camera_and_wrong_pose(self):
        for view,(eye,target) in VIEWS.items():
            c=np.zeros((48,4),"f8");eye=np.array(eye)+[.10*np.sin(79*.35),0,.08*np.sin(79*.25)]
            c[0,:3]=eye;d=np.array(target)-eye;c[3,:3]=d/np.linalg.norm(d)
            check_pose(c,view)
            other=next(k for k in VIEWS if k!=view)
            with self.assertRaises(ValueError):check_pose(c,other)
            c[0,0]+=.01
            with self.assertRaises(ValueError):check_pose(c,view)
    def test_spatial_rank_determinism(self):
        mask=np.zeros((200,400),bool);mask[5:10,5:10]=True;mask[100:102,200:202]=True
        a=stratify(mask,2);self.assertEqual(a,stratify(mask,2));self.assertEqual(len(a),2)
        self.assertTrue(all(mask[y,x] for x,y in a));self.assertEqual(stratify(mask,1),a[:1])
    def test_timing_window_and_frame_identity(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"timing.csv"
            with p.open("w",newline="") as f:
                out=csv.writer(f);out.writerow(("frame","geometry_ns","resolve_ns","forward_ns"))
                for i in range(80):out.writerow((i,1e6,2e6 if 24<=i<72 else 9e6,3e6))
            self.assertEqual(timing(Path(d))["resolve_ms"],2)
            s=p.read_text();p.write_text(s.replace("79,","78,"))
            with self.assertRaises(ValueError):timing(Path(d))
if __name__=="__main__":unittest.main()
