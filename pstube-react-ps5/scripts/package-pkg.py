"""Build and extract-check the optional homebrew PKG with .NET 10 and pinned LibProsperoPkg sources."""
from pathlib import Path
import hashlib, json, shutil, subprocess, sys, tempfile, zipfile
app = Path(__file__).resolve().parents[1]
dist = app / 'dist'
receipt = dist / 'release-2.1.1-receipt.json'
info = json.loads(receipt.read_text())
archive = dist / 'PStube-2.1.1-PS5.zip'
source = Path(sys.argv[1])
def sha(file):
    return hashlib.sha256(file.read_bytes()).hexdigest()
assert sha(archive) == info['sha256']
assert sha(source) == 'f85b26446de4c0b90e1a992a5106676a739269f040a7caa913a23d973bf0abc3'
with tempfile.TemporaryDirectory() as temp:
    tmp = Path(temp)
    with zipfile.ZipFile(source) as lib:
        assert lib.comment == b'be79990357efa6c1a873ae7443dec6e640172914'
        for name in lib.namelist():
            if name.startswith('LibProsperoPKG-main/src/LibProsperoPkg/'):
                lib.extract(name, tmp)
    # Omit the third-party sample module from the app image.
    project = tmp / 'LibProsperoPKG-main/src/LibProsperoPkg/LibProsperoPkg.csproj'
    xml = project.read_text()
    start = xml.index('<EmbeddedResource Include="PlayGo')
    end = xml.index('</EmbeddedResource>', start) + len('</EmbeddedResource>')
    project.write_text(xml[:start] + xml[end:])
    # Store app data uncompressed for compatibility with the package reader.
    assembler = project.parent / 'PFS/ProsperoPs5InnerImageAssembler.cs'
    code = assembler.read_text()
    assert code.count('CompressPayload(f.Data, storeRaw: false)') == 1
    assembler.write_text(code.replace('CompressPayload(f.Data, storeRaw: false)', 'CompressPayload(f.Data, storeRaw: true)'))
    # Exact groups of eight blocks have a final empty index entry. Use the
    # terminator there, as the writer already does for out-of-range deltas.
    layout = project.parent / 'PKG/ProsperoNapsLayoutBuilder.cs'
    code = layout.read_text()
    assert code.count('int baseG = first[8 * g];') == 1
    layout.write_text(code.replace('int baseG = first[8 * g];',
                                   'int baseG = 8 * g < numUBlocks ? first[8 * g] : numCblockInfo - 1;'))
    if sys.platform == 'darwin':
        # Use Homebrew OpenSSL on macOS, where .NET 10 lacks SHA3 support.
        crypto = Path(subprocess.check_output(['brew', '--prefix', 'openssl@3'], text=True).strip()) / 'lib/libcrypto.3.dylib'
        assert crypto.is_file()
        for file in project.parent.rglob('*.cs'):
            code = file.read_text()
            if 'SHA3_256.' in code:
                code = code.replace('using IncrementalHash hash = IncrementalHash.CreateHash(HashAlgorithmName.SHA3_256);',
                                    'using var hash = new HostSha3();')
                file.write_text(code.replace('SHA3_256.', 'HostSha3.'))
        shim = (app / 'scripts/package-sha3.cs').read_text()
        (project.parent / 'HostSha3.cs').write_text(shim.replace('OPENSSL_CRYPTO_PATH', str(crypto)))
    cli = tmp / 'cli'
    cli.mkdir()
    shutil.copyfile(app / 'scripts/package-pkg.cs', cli / 'Program.cs')
    (cli / 'pack.csproj').write_text('''<Project Sdk="Microsoft.NET.Sdk">
    <PropertyGroup><OutputType>Exe</OutputType><TargetFramework>net10.0</TargetFramework></PropertyGroup>
    <ItemGroup><ProjectReference Include="../LibProsperoPKG-main/src/LibProsperoPkg/LibProsperoPkg.csproj" /></ItemGroup>
</Project>''')
    with zipfile.ZipFile(archive) as bundle:
        names = [n for n in bundle.namelist() if n.startswith('homebrew/PStube/')]
        assert len(names) == 5
        bundle.extractall(tmp, names)
    subprocess.run(['dotnet', 'run', '--project', cli, '-c', 'Release', '-p:NuGetAudit=false', '-p:RunAnalyzers=false',
                    '--', tmp / 'homebrew/PStube', tmp / 'output'], check=True)
    pkg, = (tmp / 'output').glob('*.pkg')
    target = dist / 'PStube-2.1.1-PS5.pkg'
    shutil.copyfile(pkg, target)
    assert sha(pkg) == sha(target)
    info['pkg_sha256'] = sha(target)
    info['pkg_hardware_test'] = 'pending'
    receipt.write_text(json.dumps(info, indent=2) + '\n')
    print(target.name, sha(target))
