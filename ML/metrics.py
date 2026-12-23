import auraloss
import torch


class Losses:
    def __init__(self, device):
        self.stft = auraloss.freq.MultiResolutionSTFTLoss(
            fft_sizes=[64,128,256], hop_sizes=[16,32,64], win_lengths=[64,128,256]).to(device)

    @staticmethod
    def convergence(p, y):
        window = torch.hann_window(128, device=p.device)
        def spectrum(x):
            return torch.stft(x, 128, 32, window=window, return_complex=True).abs()
        a, b = spectrum(p), spectrum(y)
        return (a-b).norm()/b.norm().clamp_min(1e-6)

    def compute(self, p, y, choice):
        error = p-y
        if choice == "mse":
            return error.square().mean()
        if choice == "mae":
            return error.abs().mean()
        if choice == "sc":
            return self.convergence(p,y)
        esr = error.square().mean()/y.square().mean().clamp_min(1e-8)
        if choice == "esr":
            return esr
        spectral = self.stft(p[:,None],y[:,None])
        if choice == "stft":
            return spectral
        if choice == "combined":
            return esr + .02*spectral
        raise ValueError(choice)

    def report(self,p,y):
        return {k: float(self.compute(p,y,k)) for k in ("mse","mae","esr","stft","sc","combined")}
