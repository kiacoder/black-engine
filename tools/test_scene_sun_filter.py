"""Independent scalar checks of the separable continuous tent PCF contract."""
import math,random
def sample(grid,x,y,receiver,bias):
    h=len(grid);w=len(grid[0])
    def at(i,j):
        return float(receiver-bias <= (grid[j][i] if 0<=i<w and 0<=j<h else 1.))
    i=math.floor(x-.5);j=math.floor(y-.5)
    fx=x-.5-i;fy=y-.5-j
    wx=(1-fx,2-fx,1+fx,fx);wy=(1-fy,2-fy,1+fy,fy)
    return sum(wx[u]*wy[v]*at(i+u-1,j+v-1) for u in range(4) for v in range(4))/16
def reference(grid,x,y,receiver,bias):
    h=len(grid);w=len(grid[0])
    def tent(i,j):
        return sum(a*b*(receiver-bias <= (grid[j+v][i+u] if 0<=i+u<w and 0<=j+v<h else 1.))
                   for u,a in zip((-1,0,1),(1,2,1)) for v,b in zip((-1,0,1),(1,2,1)))/16
    i=math.floor(x-.5);j=math.floor(y-.5);fx=x-.5-i;fy=y-.5-j
    return (1-fy)*((1-fx)*tent(i,j)+fx*tent(i+1,j))+fy*((1-fx)*tent(i,j+1)+fx*tent(i+1,j+1))
rng=random.Random(621)
maxerr=0
for _ in range(20000):
    g=[[rng.random() for _ in range(7)] for _ in range(5)]
    x=rng.uniform(0,7);y=rng.uniform(0,5);z=rng.random();bias=rng.random()*.1
    v=sample(g,x,y,z,bias);ref=reference(g,x,y,z,bias)
    maxerr=max(maxerr,abs(v-ref))
    assert -1e-14<=v<=1+1e-14 and abs(v-ref)<1e-14
    assert sample(g,x,y,z,bias+.01)+1e-14>=v
    # Subtexel boundary continuity, including the missing-border policy.
    edge=rng.randrange(7)+.5
    assert abs(sample(g,edge-1e-7,y,z,bias)-sample(g,edge+1e-7,y,z,bias))<2e-7
    assert abs(sample([[1.]*7 for _ in range(5)],x,y,z,bias)-1)<1e-14
    assert sample([[0.]*7 for _ in range(5)],3.5,2.5,1,0)==0
assert sample([[0.]],.5,.5,1,0)==.75
print(f"PASS 20000 random tent equivalence/continuity/bias/constant field checks, max abs {maxerr:.3g}; border fallback verified")
