Addon Clothing 2.9 for classic GTA San Andreas 1.0 US

INSTALLATION

Close the game and merge the ZIP's modloader folder with the game's modloader
folder. Include the .data subfolder to install the plug-in. Mod Loader 0.3.10
reads the menu text from Addon Clothing/CLEO/cleo_text. When upgrading from
2.8, accept the replacement of addonclothing.dll inside Mod Loader.

ADDING CLOTHES

1. Open a store folder and category inside modloader/Addon Clothing/Clothes.
2. Add a ZIP or a subfolder containing one DFF and one or more TXDs.
3. Start GTA, visit that store, open the category and press Page Down.

Store folders

    Binco
    ProLaps
    Sub Urban
    Zip
    Victim
    Didier Sachs

Category folders inside each store

    Tops      Shirts and jackets
    Pants     Trousers and shorts
    Shoes     Sneakers, boots and other footwear
    Chains    Necklaces
    Watches   Watches and other wrist accessories
    Glasses   Eyewear and face accessories
    Hats      Caps, hats and headwear

Each TXD is a separate $20 option that shares the same DFF. You can use
different filenames for the model and its textures.

Existing folders such as Clothes/Tops still use Binco. Packages placed
directly inside Clothes or a store folder are treated as Tops. The
Portuguese Roupas folder and existing AddonClothing/Clothes and
AddonClothing/Roupas folders beside gta_sa.exe are also supported.

Moving a pack between stores keeps its ID and purchase. Identical copies
in two store folders list the same item in both shops. Store access follows
the game's usual unlocks.

Example

    modloader/Addon Clothing/
        Clothes/
            Binco/
                Tops/
                    Black Shirt.zip
            ProLaps/
                Shoes/
                    Sneakers/
                        sneakers.dff
                        Blue.txd
                        Black.txd
            Didier Sachs/
                Glasses/
                    Round Glasses.zip

MODELS AND TEXTURES

Use a CJ clothing DFF with all three body variants and a PC D3D9 TXD with
a single uncompressed 32-bit texture. The mod preserves the bytes,
resolution and internal names of DFF and TXD files. Assets are mounted
under unique filenames in Mod Loader.

The catalog accepts TXDs at resolutions different from CJ's base textures.
When GTA combines the two textures, the mod samples the original TXD
pixels into the composite texture the game creates in memory.

The player.img directory and shopping tables grow in memory based on the
clothes found at startup. Press Page Down and Page Up to browse the 12-item
pages in each category. Consult modloader/Addon Clothing/AddonClothing.log for skipped
assets and cache results.

SAVE GAMES

The mod saves purchases and equipped add-ons beside each classic save as
a separate companion file, for example GTASAsf1.b.addon-clothing.txt. Copy
the .b file, its companion file and the clothing packs when moving saves.

When a pack is absent, the save can load with original clothing in its slots.
Purchases are retained on another save while the mod is installed. Restore
the same DFFs and TXDs in the same category to recover those purchases.
Changing the language or renaming the ZIP preserves the clothing ID.

Companion files from earlier releases in AddonClothing/saves can still be
read. The next save records them beside the .b file. SA:COOP session
snapshots are separate from the classic save slots.

PERFORMANCE

The game prepares add-ons at startup. For loose files on NTFS, the mod
creates hard links in modloader/Addon Clothing/Automatico. On upgrade,
the previous Addon Clothing - Automatico cache is reused when it belongs
to this mod. Both folders show
names pointing to the same data on disk. On upgrade, these links replace
the corresponding old cache copies. Add or edit your clothes in
modloader/Addon Clothing/Clothes with the game closed.

ZIP entries are extracted into the cache. The mod also uses an independent
copy when the filesystem cannot create a hard link. Valid cached copies
are reused at startup.
The importer reads the player.img directory to calculate the space needed.
Mod Loader supplies the prepared assets to the game's original streaming
system.

ZIP support uses zlib. The license notice is included.
