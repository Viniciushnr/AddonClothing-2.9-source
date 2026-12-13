# Código-fonte do Addon Clothing 2.9

O projeto usa C++20 e gera um plugin x86 para o GTA San Andreas clássico
1.0 US com Mod Loader 0.3.10. A zlib usada para a leitura de ZIP está em
`auto/vendor/zlib`, junto com o aviso de licença.

## Compilar no PowerShell

Abra o PowerShell na pasta extraída e aponte para o compilador i686 do
LLVM-MinGW para Windows.

```powershell
$compiler = 'C:\llvm-mingw\bin\i686-w64-mingw32-clang++.exe'
.\build.ps1 -Compiler $compiler -Language pt-BR -Output (Join-Path $PWD 'build/PT-BR')
.\build.ps1 -Compiler $compiler -Language en -Output (Join-Path $PWD 'build/EN')
```

Cada saída gera a DLL em `modloader/.data/plugins/gta3/addonclothing.dll`
e o texto da interface em `modloader/Addon Clothing/CLEO/cleo_text/AddonClothingLocale.fxt`.
Para instalar, mescle a pasta `modloader` da compilação com a do jogo,
incluindo `.data`. Consulte `auto/LEIA-ME.txt` ou `auto/README-EN.txt`
para adicionar roupas.

## Arquivos principais

- `auto/ModLoaderBridge.cpp` integra o plugin ao Mod Loader.
- `src/AutoInput.cpp` e `src/AutoPacks.cpp` leem e montam os recursos de roupas.
- `src/ExpandedTables.cpp` amplia o diretório e as tabelas de lojas em memória.
- `src/Catalog.cpp` e `src/Pager.cpp` registram e exibem as peças.
- `src/Saves.cpp` e `src/Inventory.cpp` salvam compras e peças equipadas.
