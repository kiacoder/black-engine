"""Explicit first-parent Git bisect in disposable detached worktrees.
Never checks out or resets the user's active tree. Only run trusted commands.
Assumes a monotonic pass-to-fail transition; validates endpoints and boundary.
"""
import json
from pathlib import Path
import subprocess
import tempfile

def git(repo,*args):
    return subprocess.run(["git","-C",str(repo),*args],capture_output=True,text=True,check=True,timeout=60).stdout.strip()

def bisect(repo,good,bad,command,out,timeout=120):
    repo=Path(repo).resolve();out=Path(out).resolve()
    if not isinstance(command,list) or not command or any(not isinstance(x,str) or not x for x in command):raise ValueError("command must be an explicit argv array")
    if not 1<=timeout<=1800:raise ValueError("timeout out of range")
    good=git(repo,"rev-parse","--verify",good+"^{commit}")
    bad=git(repo,"rev-parse","--verify",bad+"^{commit}")
    history=git(repo,"rev-list","--first-parent",bad).splitlines()
    if good not in history or good==bad:raise ValueError("good must be a strict first-parent ancestor of bad")
    commits=list(reversed(history[:history.index(good)+1]))
    out.mkdir(parents=True,exist_ok=False)
    checked={}
    def test(i):
        if i in checked:return checked[i]["status"]
        commit=commits[i]
        with tempfile.TemporaryDirectory(prefix="bvg_bisect_") as folder:
            work=Path(folder)/"tree"
            git(repo,"worktree","add","--detach",str(work),commit)
            try:
                argv=[x.replace("{worktree}",str(work)).replace("{commit}",commit) for x in command]
                try:
                    p=subprocess.run(argv,cwd=work,capture_output=True,text=True,timeout=timeout,errors="replace")
                    status={0:"PASS",1:"FAIL"}.get(p.returncode,"UNKNOWN")
                    log=p.stdout+"\n"+p.stderr
                except (OSError,subprocess.TimeoutExpired) as e:
                    status="UNKNOWN";log=str(e)
                (out/(commit+".log")).write_text(log,encoding="utf-8")
            finally:
                git(repo,"worktree","remove","--force",str(work))
        checked[i]={"commit":commit,"index":i,"status":status}
        return status
    def report(status,first_bad=None):
        data={"scope":"first-parent monotonic bisect; not a proof of global monotonicity","status":status,
              "first_bad":first_bad,"tested":list(checked.values()),"commits_in_range":len(commits),"passed":status=="LOCATED"}
        (out/"bisect.json").write_text(json.dumps(data,indent=2),encoding="utf-8")
        return data
    lo,hi=0,len(commits)-1
    if test(lo)!="PASS" or test(hi)!="FAIL":return report("INVALID_ENDPOINTS")
    while hi-lo>1:
        mid=(lo+hi)//2;status=test(mid)
        if status=="UNKNOWN":return report("INCOMPLETE")
        if status=="PASS":lo=mid
        else:hi=mid
    return report("LOCATED",commits[hi])
