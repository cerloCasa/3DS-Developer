// Monete Gioco del 3DS: vedi playcoins.h.
//
// Struttura di gamecoin.dat (0x14 byte, little endian):
//   0x00 u32  magic 0x4F00
//   0x04 u16  monete totali          <- l'unico campo che tocchiamo
//   0x06 u16  monete ottenute oggi
//   0x08 u32  passi totali all'ultima moneta ottenuta
//   0x0C u32  passi del giorno
//   0x10 u16  anno, u8 mese, u8 giorno

#include "playcoins.h"

#include <3ds.h>

#define GAMECOIN_PATH    "/gamecoin.dat"
#define GAMECOIN_MAGIC   0x4F00
#define OFFSET_MAGIC     0x0
#define OFFSET_COINS     0x4

// Apre gamecoin.dat in lettura e scrittura. Chi chiama deve chiudere
// sia il file sia l'archivio.
static bool open_gamecoin(FS_Archive *archive, Handle *file)
{
	static const u32 lowpath[3] = { MEDIATYPE_NAND, 0xF000000B, 0x00048000 };
	FS_Path archive_path = { PATH_BINARY, sizeof(lowpath), lowpath };

	if (R_FAILED(FSUSER_OpenArchive(archive, ARCHIVE_SHARED_EXTDATA, archive_path)))
		return false;

	if (R_FAILED(FSUSER_OpenFile(file, *archive, fsMakePath(PATH_ASCII, GAMECOIN_PATH),
	                             FS_OPEN_READ | FS_OPEN_WRITE, 0))) {
		FSUSER_CloseArchive(*archive);
		return false;
	}

	// Controlla il magic per non scrivere su un file inatteso.
	u32 magic = 0, read = 0;
	if (R_FAILED(FSFILE_Read(*file, &read, OFFSET_MAGIC, &magic, sizeof(magic)))
	    || read != sizeof(magic) || magic != GAMECOIN_MAGIC) {
		FSFILE_Close(*file);
		FSUSER_CloseArchive(*archive);
		return false;
	}
	return true;
}

static void close_gamecoin(FS_Archive archive, Handle file)
{
	FSFILE_Close(file);
	FSUSER_CloseArchive(archive);
}

static int read_coins(Handle file)
{
	u16 coins = 0;
	u32 read = 0;
	if (R_FAILED(FSFILE_Read(file, &read, OFFSET_COINS, &coins, sizeof(coins)))
	    || read != sizeof(coins))
		return -1;
	return coins;
}

static bool write_coins(Handle file, int value)
{
	u16 coins = (u16)value;
	u32 written = 0;
	if (R_FAILED(FSFILE_Write(file, &written, OFFSET_COINS, &coins, sizeof(coins),
	                          FS_WRITE_FLUSH)))
		return false;
	return written == sizeof(coins);
}

int PLAYCOINS_read(void)
{
	FS_Archive archive;
	Handle file;
	if (!open_gamecoin(&archive, &file))
		return -1;

	int coins = read_coins(file);
	close_gamecoin(archive, file);
	return coins;
}

bool PLAYCOINS_set(int value)
{
	if (value < 0 || value > PLAYCOINS_MAX)
		return false;

	FS_Archive archive;
	Handle file;
	if (!open_gamecoin(&archive, &file))
		return false;

	bool ok = write_coins(file, value);
	close_gamecoin(archive, file);
	return ok;
}

bool PLAYCOINS_add(int value)
{
	FS_Archive archive;
	Handle file;
	if (!open_gamecoin(&archive, &file))
		return false;

	// Lettura e scrittura con lo stesso file aperto.
	bool ok = false;
	int coins = read_coins(file);
	if (coins >= 0) {
		long total = (long)coins + value;
		if (total >= 0) {
			if (total > PLAYCOINS_MAX)
				total = PLAYCOINS_MAX;
			ok = write_coins(file, (int)total);
		}
	}

	close_gamecoin(archive, file);
	return ok;
}
