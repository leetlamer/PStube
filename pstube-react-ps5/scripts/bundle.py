"""Bundle JSX and the pinned upstream UI runtime without using a network service."""
from pathlib import Path
import hashlib, os, subprocess, tarfile
APP=Path(__file__).resolve().parents[1]
REF=APP.parent/'reference'
JS=APP/'build/js-assets'
BUILD=APP/'build/release-2.0.0'
FRAMEWORK=REF/'ps5-react-8ac27130f418f715f6ceeacd4ce028af397dab14'
ENGINE=REF/'embedded-react-cf5dfe4fae966fe21a265acc3dd3b054d245f981/bridges/quickjs/js'
packages={
    'react':('react-18.3.1','8d9bed01a672e7eaf387942d781ad47c6a43089a30a0306060f9fd5ac7870347'),
    'react-reconciler':('react-reconciler-0.29.2','834aa8bb717d4e72dfff0ac691de560ae67dec23ff959ed3b72f3d31fd6d4a20'),
    'scheduler':('scheduler-0.23.2','e4f1d8fe63a9ab93ef66c92b0ad1af9c1326adbf7f1bd5e9053cac0fee6f26ae'),
    'esbuild-platform':('esbuild-darwin-arm64-0.28.2','1980cde09749094452b20d36ff267585ccb3f72749c7bc97291cd9996ccf5a2a')}
def bundle():
    BUILD.mkdir(parents=True,exist_ok=True)
    for name,(archive,sha) in packages.items():
        path=REF/'archives'/(archive+'.tgz')
        if hashlib.sha256(path.read_bytes()).hexdigest()!=sha:raise ValueError(path.name+' checksum mismatch')
        dest=JS/'node_modules'/name
        with tarfile.open(path) as t:
            for member in t:
                if not member.isfile():continue
                target=dest/Path(member.name).relative_to('package')
                if not target.resolve().is_relative_to(dest):raise ValueError(member.name)
                target.parent.mkdir(parents=True,exist_ok=True)
                target.write_bytes(t.extractfile(member).read())
    esbuild=JS/'node_modules/esbuild-platform/bin/esbuild';esbuild.chmod(0o755)
    output=BUILD/'ui.js'
    subprocess.run([esbuild,APP/'ui/app.jsx','--bundle','--platform=neutral','--format=iife',
        '--main-fields=main','--minify','--target=es2019','--define:process.env.NODE_ENV="production"',
        '--alias:embedded-renderer='+str(ENGINE/'src/renderer.js'),
        '--alias:ps5-window='+str(FRAMEWORK/'runtime/js/focus/window.js'),
        '--outfile='+str(output)],check=True,env={**os.environ,'NODE_PATH':str(JS/'node_modules')})
    code=output.read_text()
    assert ')PSTUBE_JS"' not in code
    (BUILD/'react_bundle.h').write_text('#pragma once\nstatic constexpr char ReactBundle[]=R"PSTUBE_JS('+code+')PSTUBE_JS";\n')
if __name__=='__main__':bundle()
