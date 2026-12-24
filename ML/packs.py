"""Model identity is independent of checkpoint filenames."""
def pack(family, tape, ips, rate, hidden):
    if rate not in {16:(44100,48000,96000), 32:(88200,96000,192000)}.get(hidden, ()):
        raise ValueError("Unsupported rate or width")
    quality = "HQ" if hidden == 32 else "STD"
    prefix = "nt1-hq" if hidden == 32 else "nt1"
    if family == "akai-4000d" and tape == "Scotch" and ips == 3.75:
        prefix += "-akai"
        origin = dict(source="https://doi.org/10.5281/zenodo.8085482", source_rate=44100,
                      archive_md5="71d03a5339f3276223ec293effe0e161",
                      profile="Akai 4000D Scotch 3.75 IPS", normalization="none")
    elif family == "akai-4000d" and tape == "Maxell" and ips == 7.5:
        prefix += "-akai"
        origin = dict(source="https://doi.org/10.5281/zenodo.8085482", source_rate=44100,
                      prefix_sha256="484ce9165c88ea80256caae26fcec8612b7b85e0520f3ff4451049f97511b096",
                      profile="Akai 4000D Maxell 7.5 IPS", normalization="none")
    elif family == "virtual-tape" and tape == "CHOWTape" and ips in (3.75,7.5):
        origin = dict(source="ML/teacher.py", source_rate=rate, normalization="none",
                      profile=f"CHOWTape 2.11.4 {ips} IPS" + (" (HQ 2x)" if hidden==32 else ""))
    else:
        raise ValueError("Unverified family, tape or speed")
    return dict(id=f"{prefix}-{rate}-{ips}", family=family, tape=tape, ips=ips, rate=rate,
                quality=quality, hidden=hidden, **origin)


def parity_input():
    """Silence, impulse, sine and noise used to compare PyTorch with the C++ engine."""
    import torch
    x = torch.randn(4,2048,generator=torch.Generator().manual_seed(123))*.4
    x[0].zero_()
    x[1].zero_()
    x[1,0] = 1
    x[2] = torch.sin(torch.arange(2048)*.134)
    return x
