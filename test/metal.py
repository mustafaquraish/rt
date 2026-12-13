"""Run from the repo root after make. No third-party image libraries needed."""
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory


def render(scene, backend, samples, output):
    result = run(["./raytrace", scene, "--backend", backend, "-s", str(samples),
                  "-r", "151x103", "-o", output], capture_output=True, check=False)
    assert result.returncode == 0, result.stderr.decode()
    if backend == "metal":
        assert b"Metal:" in result.stdout, "expected a GPU dispatch"
    header, size, peak, data = output.read_bytes().split(b"\n", 3)
    assert (header, size, peak) == (b"P6", b"151 103", b"255")
    assert len(data) == 151 * 103 * 3 and max(data) > 0
    return data


with TemporaryDirectory(dir="build") as directory:
    root = Path(directory)
    # Odd dimensions exercise edge threadgroups. A4 crosses multiple sample
    # batches. Stochastic integrators use different CPU and GPU random streams.
    for scene, samples, tolerance in [
        ("A2", 1, 0.2), ("SOR", 1, 0.2), ("A4", 65, 12),
        ("Scratch", 16, 3), ("Occlusion", 16, 12),
    ]:
        cpu = render(scene, "cpu", samples, root / "cpu.ppm")
        gpu = render(scene, "metal", samples, root / "metal.ppm")
        error = sum(abs(a - b) for a, b in zip(cpu, gpu)) / len(cpu)
        print(f"{scene}: mean absolute channel error {error:.3f}/255")
        assert error < tolerance, scene
        if scene == "A4":
            assert gpu == render(scene, "metal", samples, root / "repeat.ppm")

    # Unsupported renderer and geometry must not silently render on the CPU.
    output = root / "unsupported.ppm"
    for scene in ["Test", "csg"]:
        result = run(["./raytrace", scene, "-b", "metal", "-o", output],
                     capture_output=True)
        assert result.returncode != 0 and b"--backend cpu" in result.stderr
        assert not output.exists()
