"""Run against an extracted MT4.1 QEMU kit. No device access."""
import fcntl
import json
from pathlib import Path
import shutil
import sys
import tempfile
from unittest.mock import patch

import trial

kit=Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    for name in trial.PINNED:
        shutil.copyfile(kit/name,root/name)
    for name in trial.PINNED:
        (root/name).write_bytes(b'wrong input')
        with patch.object(trial.sp,'Popen',side_effect=AssertionError('unexpected launch')):
            try:
                trial.trial(root,'normal')
            except ValueError as err:
                assert name in str(err)
            else:
                raise AssertionError(name)
        shutil.copyfile(kit/name,root/name)
        print('PASS rejected',name)
    with (root/'.trial.lock').open('a') as lock:
        fcntl.flock(lock,fcntl.LOCK_EX)
        try:
            trial.trial(root,'normal')
        except BlockingIOError:
            print('PASS concurrent trial blocked')
        else:
            raise AssertionError('lock')
    pending=root/'.restore-pending'
    trial.persist(pending,dict(remaining=0))
    (root/'candidate').write_bytes(b'corrupt')
    trial.trial(root,'normal')
    assert not pending.exists()
    state=json.loads(next((root/'logs').glob('*/state.json')).read_text())
    assert state['candidate']=='skipped-after-interruption' and state['fallback']=='ok'
    print('PASS recovery-only restart')
