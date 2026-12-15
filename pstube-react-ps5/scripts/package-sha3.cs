// Host-only SHA3-256 adapter for .NET on macOS. The PS5 application does not link this.
using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Security.Cryptography;

internal sealed class HostSha3 : IDisposable {
    private const string Library = "OPENSSL_CRYPTO_PATH";
    [DllImport(Library)] private static extern IntPtr EVP_sha3_256();
    [DllImport(Library)] private static extern unsafe int EVP_Digest(byte* data, nuint size,
        byte* result, out uint length, IntPtr algorithm, IntPtr engine);
    private static readonly IntPtr Algorithm = EVP_sha3_256();
    public static bool IsSupported => Algorithm != IntPtr.Zero;
    static HostSha3() {
        if (!IsSupported || Convert.ToHexString(HashData("abc"u8)) !=
            "3A985DA74FE225B2045C172D6BD390BD855F086E3E9D525B46BFE24511431532")
            throw new CryptographicException("SHA3-256 self-test failed");
    }
    public static unsafe int HashData(ReadOnlySpan<byte> input, Span<byte> output) {
        if (output.Length < 32) throw new ArgumentException(nameof(output));
        fixed (byte* src = input, dst = output) {
            if (EVP_Digest(src, (nuint)input.Length, dst, out uint size, Algorithm, IntPtr.Zero) != 1 || size != 32)
                throw new CryptographicException("OpenSSL digest failed");
        }
        return 32;
    }
    public static byte[] HashData(ReadOnlySpan<byte> data) {
        var result = new byte[32];
        HashData(data, result);
        return result;
    }
    public static byte[] HashData(Stream data) {
        using var bytes = new MemoryStream();
        data.CopyTo(bytes);
        return HashData(bytes.GetBuffer().AsSpan(0, checked((int)bytes.Length)));
    }
    private readonly MemoryStream buffer = new();
    public void AppendData(ReadOnlySpan<byte> part) => buffer.Write(part);
    public byte[] GetHashAndReset() {
        var result = HashData(buffer);
        buffer.SetLength(0);
        return result;
    }
    public void Dispose() => buffer.Dispose();
}
