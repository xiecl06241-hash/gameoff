"""Run packaged regression checks, including the deliberately failing test path.

Default: run the passing and deliberately failing self-test cases.
--self-test: run only the passing packaged self-test.
--verify-no-tests: fail when a Shipping package still contains the ShiftStoreTests module.
"""
from pathlib import Path
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
EXE = ROOT / 'Builds/Windows/ShiftStore.exe'
OUT = ROOT / 'Saved/QA'
OUT.mkdir(parents=True, exist_ok=True)
LOCAL = Path(os.environ['LOCALAPPDATA']) / 'ShiftStore/Saved'
SAVED_DIRS = (ROOT / 'Saved', ROOT / 'Builds/Windows/ShiftStore/Saved', LOCAL)
PACKAGE_CONFIG = OUT / 'package_config.json'

# ShiftStore.Target.cs only drops ShiftStoreTests from Shipping builds; non-Shipping
# packages intentionally carry it so Tools/check_*.py can drive the packaged game.
TEST_MODULE_MARKERS = ('FEEDBACK_CHECK', 'LOCALIZATION_CHECK', 'PAUSE_CHECK', 'SENSITIVITY_CHECK')


def player_saves():
    result = {}
    for folder in SAVED_DIRS:
        path = folder / 'SaveGames/ShiftStoreSlot.sav'
        result[str(path)] = hashlib.sha256(path.read_bytes()).hexdigest() if path.exists() else None
    return result


def run_case(force_failure=False):
    case = 'expected_failure' if force_failure else 'pass'
    before = player_saves()
    log = OUT / f'gameplay_{case}.log'
    args = [str(EXE), '/Game/ShiftStore/Maps/Normal', '-NullRHI', '-unattended',
            '-benchmark', '-fps=60', '-seconds=60', '-ShiftSelfTest', '-ShiftSelfTestExit',
            '-abslog=' + log.as_posix()]
    if force_failure:
        args.append('-ShiftSelfTestForceFailure')
    started = time.time()
    process = subprocess.Popen(args, cwd=EXE.parent)
    try:
        code = process.wait(timeout=90)
    except subprocess.TimeoutExpired:
        subprocess.run(['taskkill', '/PID', str(process.pid), '/T', '/F'], capture_output=True)
        raise RuntimeError(f'{case}: self-test timed out')

    reports = [folder / 'gameplay_selftest.json' for folder in SAVED_DIRS]
    fresh = [p for p in reports if p.exists() and p.stat().st_mtime >= started]
    assert fresh, f'{case}: no fresh self-test report; inspect {log}'
    report_path = max(fresh, key=lambda p: p.stat().st_mtime)
    report = json.loads(report_path.read_text(encoding='utf-8-sig'))
    assert player_saves() == before, f'{case}: player save changed'
    assert report['test_save_slot'].startswith('ShiftStoreSelfTest_')
    assert report['checks']['formal_save_unchanged'] and report['checks']['test_slot_cleaned']
    if force_failure:
        assert code == 1 and report['passed'] is False, f'Expected failure exit 1, got {code}'
        assert report['checks']['forced_failure'] is False
        assert all(ok for name, ok in report['checks'].items() if name != 'forced_failure')
    else:
        assert code == 0 and report['passed'] is True, f'Self-test failed (exit {code}): {report}'
        assert len(report['checks']) >= 18 and all(report['checks'].values())
    report['process_exit_code'] = code
    report['external_player_save_hashes_unchanged'] = True
    target = OUT / f'gameplay_{case}.json'
    target.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps({'case': case, 'exit_code': code, 'checks': len(report['checks']),
                      'passed': report['passed'], 'player_save_unchanged': True}))
    return target


def package_client_config():
    if not PACKAGE_CONFIG.exists():
        raise SystemExit(
            f'{PACKAGE_CONFIG} is missing; run .github/scripts/build_windows.py before --verify-no-tests')
    return json.loads(PACKAGE_CONFIG.read_text(encoding='utf-8'))['client_config']


def find_test_marker(data):
    for name in TEST_MODULE_MARKERS:
        if name.encode('ascii') in data or name.encode('utf-16-le') in data:
            return name
    return None


def verify_no_tests():
    config = package_client_config()
    if config != 'Shipping':
        print(f'{config} package intentionally contains the ShiftStoreTests module; '
              'skipping the test-module scan.', flush=True)
        return 0

    package = ROOT / 'Builds/Windows'
    assert package.is_dir(), f'{package} is missing'
    problems = []
    for path in package.rglob('*'):
        if not path.is_file():
            continue
        if 'ShiftStoreTests' in path.name:
            problems.append(f'staged test module file: {path.relative_to(ROOT)}')
            continue
        if path.suffix.lower() not in ('.exe', '.dll'):
            continue
        marker = find_test_marker(path.read_bytes())
        if marker:
            problems.append(f'{path.relative_to(ROOT)}: contains test module marker {marker}')
    if problems:
        print('\n'.join(problems), file=sys.stderr)
        return 1
    print('Shipping package contains no ShiftStoreTests module.', flush=True)
    return 0


def main():
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--self-test', action='store_true',
                      help='run only the passing packaged self-test')
    mode.add_argument('--verify-no-tests', action='store_true',
                      help='fail when a Shipping package still contains the ShiftStoreTests module')
    args = parser.parse_args()

    if args.verify_no_tests:
        return verify_no_tests()

    assert EXE.exists(), 'Build the Windows package first'
    if args.self_test:
        run_case()
        return 0

    passed = run_case()
    negative = run_case(force_failure=True)
    verification = ROOT / 'Verification'
    verification.mkdir(exist_ok=True)
    shutil.copy2(passed, verification / 'gameplay_selftest.json')
    shutil.copy2(negative, verification / 'gameplay_selftest_failure.json')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
