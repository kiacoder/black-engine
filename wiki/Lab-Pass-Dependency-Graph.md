# Lab: order render passes and detect a cycle

A pass must not read a result before its producer runs. This teaching graph models explicit predecessor relationships. Repeatedly schedule one pass whose predecessors have all finished; if work remains when none is ready, the dependency declarations contain a cycle.

Save the code block as lab.py and run it with Python 3. No packages or GPU are needed.

~~~python
def schedule(deps):
    names = set(deps)
    if any(not upstream <= names for upstream in deps.values()):
        raise ValueError('unknown predecessor')
    order, done = [], set()
    while len(done) != len(names):
        ready = sorted(n for n in names-done if deps[n] <= done)
        if not ready:
            raise ValueError('cycle')
        chosen = ready[0]
        order.append(chosen)
        done.add(chosen)
    return order

passes = {'present': {'tone map'}, 'tone map': {'scene'},
          'scene': {'shadow'}, 'shadow': set()}
assert schedule(passes) == ['shadow', 'scene', 'tone map', 'present']
for bad, message in [({'a': {'b'}, 'b': {'a'}}, 'cycle'),
                     ({'a': {'missing'}}, 'unknown predecessor')]:
    try:
        schedule(bad)
    except ValueError as exc:
        assert str(exc) == message
    else:
        raise AssertionError('invalid graph accepted')
print(' -> '.join(schedule(passes)))
~~~

The alphabetical tie-breaker gives repeatable teaching output; it doesn't model GPU preference or offer a GPU barrier. Real frame graphs must additionally track what resources are read/written, states, hazards, alias lifetimes and cross-queue dependencies. This simple implementation rescans unscheduled passes; a production implementation would usually track incoming edge counts and a ready set.

**Change one variable:** Add a parallel UI pass, then make present depend on both tone map and UI. Check only the required ordering relationships; independent passes can be scheduled in either order.

Read [Frame graph evidence](Frame-Graph-Evidence.md), [GPU synchronization](GPU-Synchronization-and-Frame-Graphs.md), and [Khronos synchronization examples](https://docs.vulkan.org/guide/latest/synchronization_examples.html).

**Failure order.** An unknown dependency is an input error even if the remaining graph is acyclic. Only after every referenced pass exists does an empty ready set with unfinished work establish a cycle.
