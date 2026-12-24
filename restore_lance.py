from pathlib import Path
import hashlib
root=Path(__file__).resolve().parent
out=root/'Plugin/FactoryOutpost/Content/Lance.bin'
data=b''.join(p.read_bytes() for p in sorted((root/'Lance').glob('*.part')))
if hashlib.sha256(data).hexdigest()!='fa4fb468eabf1bacdf69ba072d50e7241382ab8fbaf0316360123deac07a210c':raise ValueError('Invalid Lance chunks')
if out.exists() and out.read_bytes()!=data:raise FileExistsError(out)
if not out.exists():out.write_bytes(data)
