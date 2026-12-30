"""After hosttest/covers/build.sh, stress the R1 and R0 home/ROM allocation cycles."""
from pathlib import Path
import tempfile, subprocess, os

with tempfile.TemporaryDirectory() as tmp:
    card = Path(tmp) / 'card'
    games = card / 'roms/NES'
    games.mkdir(parents=True)
    for i, size in enumerate([32, 256, 512, 1024, 1280, 256]):
        with (games / f'{i}.nes').open('wb') as f:
            f.write(b'NES\x1a' + bytes([size//16, 0, 0x50 if i==5 else 0]))
            f.truncate(size*1024+16)
    actions = ' '.join(f'{20+i*3}:play=/roms/NES/{i%6}.nes' for i in range(120))
    for mb, boot in [(2,64),(2,192),(8,64)]:
        env = dict(os.environ, R8_SIM='new', R8_PSRAM_MB=str(mb), R8_LWMEM_KB=str(mb*1024), R8_BOOT_KB=str(boot))
        out = Path(tmp) / f'out{mb}-{boot}'
        out.mkdir()
        result = subprocess.run([Path(__file__).parent/'covers/home_host', card, out, actions],
                                env=env, stdout=subprocess.PIPE, text=True)
        print(mb, boot, result.stdout[-240:])
        result.check_returncode()
        assert '120 games, 0 did not start, 0 restarts' in result.stdout and '0 stops' in result.stdout
