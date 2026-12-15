// Build the PS5 homebrew package from the same five files as the release ZIP.
using System;
using System.IO;
using System.Linq;
using System.Text.Json;
using LibProsperoPkg;
using LibProsperoPkg.Content;
using LibProsperoPkg.PKG;

var src = Path.GetFullPath(args[0]);
var output = Path.GetFullPath(args[1]);
var metadata = JsonDocument.Parse(File.ReadAllBytes(Path.Combine(src, "sce_sys/param.json"))).RootElement;
var id = metadata.GetProperty("contentId").GetString()!;
var readiness = ProsperoLaunchReadiness.InspectAppRoot(src);
if (!readiness.IsLaunchReady) throw new InvalidDataException(string.Join(", ", readiness.Issues));
var options = new ProsperoBuildOptions {
    Mode = ProsperoPackageMode.Homebrew, SourceFolder = src, OutputFolder = output,
    ContentId = id, TitleId = metadata.GetProperty("titleId").GetString()!,
    Title = metadata.GetProperty("localizedParameters").GetProperty("en-US").GetProperty("titleName").GetString()!,
    Version = "02.01", LicenseFree = true, GenerateParamJsonIfMissing = false
};
var result = ProsperoPackageBuilder.Build(options);
foreach (var warning in result.Warnings) Console.WriteLine("Warning " + warning);
var file = result.OutputPath;
var report = ProsperoPkgValidator.Validate(file, id);
foreach (var check in report.Checks) Console.WriteLine($"{check.Status} {check.Name} {check.Detail}");
if (!report.Accepted) throw new InvalidDataException("PKG structural check failed");
var package = ProsperoPkgReader.Read(file);
if (package.Fih == null || package.Header?.ContentId != id) throw new InvalidDataException("Wrong package or content ID");
using (var stream = File.OpenRead(file)) {
    foreach (var (number, name) in new[] { (0x2000, "param.json"), (0x1200, "icon0.png") }) {
        var entry = package.Entries.Single(e => e.RawId == number);
        stream.Position = checked((long)package.Fih.EmbeddedCntOffset + entry.DataOffset);
        var buffer = new byte[entry.DataSize];
        stream.ReadExactly(buffer);
        var expected = File.ReadAllBytes(Path.Combine(src, "sce_sys", name));
        if (name == "param.json") {
            // The PKG writer promotes the two placeholder version fields to its 2.00 baseline.
            var json = System.Text.Encoding.UTF8.GetString(expected);
            foreach (var field in new[] { "sdkVersion", "requiredSystemSoftwareVersion" })
                json = json.Replace($"\"{field}\": \"0x0000000000000000\"", $"\"{field}\": \"0x0200000000000000\"");
            expected = System.Text.Encoding.UTF8.GetBytes(json);
        }
        if (!buffer.SequenceEqual(expected)) throw new InvalidDataException(name);
    }
}
var target = Path.Combine(output, "extracted");
var manifest = ProsperoPackageExtractor.Extract(file, target, options.Passcode);
if (manifest.IsRetail || manifest.ContentId != id) throw new InvalidDataException("Unexpected package identity");
foreach (var name in new[] { "eboot.bin", "sce_module/libc.prx", "fixtures/pstube-ca.pem" }) {
    if (!File.ReadAllBytes(Path.Combine(src, name)).SequenceEqual(File.ReadAllBytes(Path.Combine(target, name))))
        throw new InvalidDataException(name);
}
if (Directory.GetFiles(target, "*.sprx", SearchOption.AllDirectories).Length != 0)
    throw new InvalidDataException("Unexpected extra runtime module");
Console.WriteLine("PASS: package validation and five files including normalized version metadata");
