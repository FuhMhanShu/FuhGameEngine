Lies und befolge [AGENTS.md](../AGENTS.md) im Stammordner des Repositorys.

Wichtig für Meshes: FuhGLCore hat eine fertige CSG-Funktion (`<fuhgl/render/solid.hpp>`,
Operatoren `|`, `-`, `&`). Nutze sie für komplexe NPCs und andere Meshes.
Einzelheiten: [docs/concepts/csg-meshes.md](../docs/concepts/csg-meshes.md).

LOD (Detailstufen) gibt es ebenfalls fertig: `makeLodMesh` für Meshes, `physics::StreamedScene`
für Landschaften. Einzelheiten: [docs/concepts/lod.md](../docs/concepts/lod.md).
