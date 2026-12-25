# SPDX-License-Identifier: GPL-3.0-or-later
"""What a host check script prints: the failures with their details and the summary, never the passes.

GitHub cuts long logs, and the failures were lost among thousands of PASS lines. The complete output stays in the
.log file that each script writes.
"""


def report(run, name=None):
    """Prints the short version of a finished check program (subprocess.CompletedProcess with text output)."""
    lines = [line for line in run.stdout.splitlines() if line.strip()]
    failures = [line for line in lines[:-1] if line.startswith(('FAIL', '       '))]  # details are indented
    if run.returncode and not any(line.startswith('FAIL') for line in lines):  # it crashed: show where
        failures = lines[-20:-1] + [run.stderr.strip(), f'FAIL exit code {run.returncode} without a failed check']
    if name:
        print(name)
    print('\n'.join(line for line in failures + lines[-1:] if line), flush=True)
