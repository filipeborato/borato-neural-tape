"""Measure the complete validation process and board-wide CUDA telemetry."""
import csv
import subprocess
import time
from pathlib import Path

with Path("validation/device.csv").open("w",newline="") as output:
    writer = csv.writer(output)
    writer.writerow(["elapsed_s","board_util_percent","board_used_MiB"])
    start = time.monotonic()
    app = subprocess.Popen(["ctest","--preset","release","-R","NT1Standalone|CudaCheck","--timeout","90"])
    while app.poll() is None:
        row = subprocess.check_output(["nvidia-smi","-i","0",
              "--query-gpu=utilization.gpu,memory.used","--format=csv,noheader,nounits"],text=True)
        writer.writerow([round(time.monotonic()-start,3),*map(int,row.split(","))])
        time.sleep(.2)
    if app.returncode:
        raise SystemExit(app.returncode)
