"""Generate app-owned title metadata without changing title identity."""
import copy

def versioned_title(template, version):
    if not isinstance(version, int) or not 1 <= version <= 999:
        raise ValueError("version must be an integer from 1 to 999")
    metadata = copy.deepcopy(template)
    for language, entry in metadata["localizedParameters"].items():
        if isinstance(entry, dict):
            display_version = {196: "1.1.0", 200: "1.2.0"}.get(version, str(version))
            entry["titleName"] = f"PStube v.{display_version}"
    metadata["contentVersion"] = f"01.{version:03d}.001"
    return metadata
