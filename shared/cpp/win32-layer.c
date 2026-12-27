// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along
// with this program; if not, write to the Free Software Foundation, Inc.,
// 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

// Shared by the Emu28+, Emu42+, Emu48+ and Emu71+ Android apps (emuplus-android-common).
// Per-app behavior is chosen by the switches in each app's common-config.h; see
// win32-layer.h and docs/CONFIG.md.

#include "core/pch.h"
#include <fcntl.h>
#include <limits.h>
#include <unistd.h>
#include <errno.h>
#include <sys/mman.h>
#include <pthread.h>
#include <semaphore.h>
#include <android/bitmap.h>
#include <sys/socket.h>
#include "core/resource.h"
#include "win32-layer.h"
#include "win32-io.h"
#include "emu.h"
#include "picture-swap.h"
#include "core/lodepng.h"
#include "win32-string.h"
#if COMMON_PHOTO_ASSET_MANAGER
#include <android/asset_manager_jni.h>
#endif


extern JavaVM *java_machine;
extern jobject bitmapMainScreen;
extern AndroidBitmapInfo androidBitmapInfo;
//extern RECT mainViewRectangleToUpdate;

extern HANDLE hWnd;
extern LPTSTR szTitle;
LPTSTR szCurrentAssetDirectory = NULL;
LPTSTR szCurrentContentDirectory = NULL;
AAssetManager *assetManager;
#if COMMON_PHOTO_ASSET_MANAGER
// The signed Photo Faceplates companion's assets, searched after the app's own.
static pthread_mutex_t photoLock = PTHREAD_MUTEX_INITIALIZER;
static AAssetManager *photoManager;
static jobject photoOwner;

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_setPhotoAssets(
        JNIEnv *env, jclass cls, jobject assets) {
    pthread_mutex_lock(&photoLock);
    if (photoOwner) (*env)->DeleteGlobalRef(env, photoOwner);
    photoOwner = assets ? (*env)->NewGlobalRef(env, assets) : NULL;
    photoManager = photoOwner ? AAssetManager_fromJava(env, photoOwner) : NULL;
    pthread_mutex_unlock(&photoLock);
}
#endif
const TCHAR *assetsPrefix = _T("assets/");
size_t assetsPrefixLength;
const TCHAR *contentScheme = _T("content://");
size_t contentSchemeLength;
const TCHAR *documentScheme = _T("document:");
size_t documentSchemeLength;
const TCHAR *comPrefix = _T("\\\\.\\");
size_t comPrefixLength;
TCHAR szFilePathTmp[MAX_PATH];


DWORD GetLastError(VOID) {
#if COMMON_GETLASTERROR_ERRNO
	// Emu48+'s SD card code pairs this with SetLastError(e) (errno = e) and
	// SetFilePointer clearing errno on success.
	return errno;
#else
	//TODO
	return NO_ERROR;
#endif
}


static void initTimer();

HBITMAP rootBITMAP;

void win32Init() {
	initTimer();

	assetsPrefixLength = _tcslen(assetsPrefix);
	contentSchemeLength = _tcslen(contentScheme);
	documentSchemeLength = _tcslen(documentScheme);
	comPrefixLength = _tcslen(comPrefix);

	rootBITMAP = CreateCompatibleBitmap(NULL, 0, 0);
}

int abs(int i) {
	return i < 0 ? -i : i;
}


VOID OutputDebugString(LPCSTR lpOutputString) {
	LOGD("%s", lpOutputString);
}

DWORD GetCurrentDirectory(DWORD nBufferLength, LPTSTR lpBuffer) {
	if (getcwd(lpBuffer, nBufferLength)) {
		return nBufferLength;
	}
	return 0;
}

BOOL SetCurrentDirectory(LPCTSTR path) {
	// Set the current directory for the next calls to CreateFile() API with a relative path.

	szCurrentContentDirectory = NULL;
	szCurrentAssetDirectory = NULL;

	if (path == NULL)
		return FALSE;

	if (_tcsncmp(path, contentScheme, contentSchemeLength) == 0) {
		// Set the current directory with an URL with the scheme "content://".
		szCurrentContentDirectory = (LPTSTR) path;
		return TRUE;
	} else if (_tcsncmp(path, assetsPrefix, assetsPrefixLength) == 0) {
		// Set the current directory with a path to target the Android asset folders (embedded in the app).
		szCurrentAssetDirectory = (LPTSTR) (path + assetsPrefixLength * sizeof(TCHAR));
		return TRUE;
	} else
		// Set the current directory using the file system "chdir" API. Deprecated, not supported by Android >= 10.
		return chdir(path) == 0; // chdir returns 0 on success; Win32 returns TRUE

}

extern BOOL settingsPort2en;
extern BOOL settingsPort2wr;

#define MAX_CREATED_COMM 30
static HANDLE comms[MAX_CREATED_COMM];
static pthread_mutex_t commsLock;


HANDLE CreateFile(LPCTSTR lpFileName, DWORD dwDesiredAccess, DWORD dwShareMode,
                  LPVOID lpSecurityAttributes, DWORD dwCreationDisposition,
                  DWORD dwFlagsAndAttributes, LPVOID hTemplateFile) {
	FILE_LOGD("CreateFile(lpFileName: \"%s\", dwDesiredAccess: 0x%08x)", lpFileName, dwShareMode);

#if COMMON_SAF_PATHS == COMMON_SAF_PATHS_MARKER
	// GetFullPathName() turned the chosen SAF tree into this marker (Emu42+).
	if (!strncmp(lpFileName, COMMON_SAF_MARKER, sizeof(COMMON_SAF_MARKER) - 1)) {
		lpFileName += sizeof(COMMON_SAF_MARKER) - 1;
		SetCurrentDirectory(szEmuDirectory);
	}
#elif COMMON_SAF_PATHS == COMMON_SAF_PATHS_CHILD_DIRECT
	// The core joins "<tree>\<name>"; open <name> inside the chosen SAF tree (Emu28+).
	const size_t rootLen = strlen(szEmuDirectory);
	BOOL treeChild = !strncmp(szEmuDirectory, "content://", 10) && rootLen &&
	                 !strncmp(lpFileName, szEmuDirectory, rootLen) && lpFileName[rootLen] == '\\';
	if (treeChild) lpFileName += rootLen + 1;
#endif

	BOOL foundCOMPrefix = _tcsncmp(lpFileName, comPrefix, comPrefixLength) == 0;
	if (foundCOMPrefix) {

		int serialPortId = openSerialPort(lpFileName);
		if (serialPortId > 0) {
			// We try to open a COM/Serial port
			HANDLE handle = malloc(sizeof(struct _HANDLE));
			memset(handle, 0, sizeof(struct _HANDLE));
			handle->handleType = HANDLE_TYPE_COM;
			handle->commEvent = CreateEvent(NULL, FALSE, FALSE, NULL);
			handle->commId = serialPortId;

			pthread_mutex_lock(&commsLock);
			handle->commIndex = -1;
			for (int i = 0; i < MAX_CREATED_COMM; i++) {
				if (comms[i] == NULL) {
					handle->commIndex = i;
					comms[handle->commIndex] = handle;
					break;
				}
			}
			pthread_mutex_unlock(&commsLock);

			SERIAL_LOGD("CreateFile(lpFileName: \"%s\", ...) commId: %d, commIndex: %d", lpFileName,
			            handle->commId, handle->commIndex);

			return handle;
		} else
			return (HANDLE) INVALID_HANDLE_VALUE;
	}

	// An absolute path is a real file: never an asset or a SAF-relative name.
	BOOL forceNormalFile = lpFileName[0] == '/';
	securityExceptionOccured = FALSE;
#if EMUXX == 48
	if (_tcscmp(lpFileName, szPort2Filename) == 0) {
		// Special case for Port2 filename
		forceNormalFile = TRUE;
		if (!settingsPort2wr && (dwDesiredAccess & GENERIC_WRITE))
			return (HANDLE) INVALID_HANDLE_VALUE;
	}
#endif

#if COMMON_SAF_PATHS == COMMON_SAF_PATHS_CHILD_SETDIR
	// The pinned core joins KML paths before opening them (Emu48+). SAF enumerates
	// children through DocumentFile, so translate only children of this exact tree.
	size_t rootLen = strlen(szEmuDirectory);
	if (rootLen && !strncmp(szEmuDirectory, "content://", 10) &&
	    !strncmp(lpFileName, szEmuDirectory, rootLen) &&
	    (lpFileName[rootLen] == '/' || lpFileName[rootLen] == '\\')) {
		lpFileName += rootLen + 1;
		if (!*lpFileName || strchr(lpFileName, '/') || strchr(lpFileName, '\\'))
			return INVALID_HANDLE_VALUE;
		SetCurrentDirectory(szEmuDirectory);
	}
#endif

	BOOL foundDocumentScheme = _tcsncmp(lpFileName, documentScheme, documentSchemeLength) == 0;
	BOOL urlContentSchemeFound = _tcsncmp(lpFileName, contentScheme, contentSchemeLength) == 0;

	if (chooseCurrentKmlMode == ChooseKmlMode_FILE_OPEN ||
	    chooseCurrentKmlMode == ChooseKmlMode_FILE_OPEN_WITH_FOLDER) {
		// A E48 state file can contain a path to the KML script.
		if (foundDocumentScheme) {
			// Keep for compatibility:
			// When the state file is created or saved with this Android version,
			// an URL like: document:content://<KMLFolderURL>|content://<KMLFileURL>
			// is created and saved in the state file.
			// Here we want to open a file (lpFileName) which contains the prefix "document:"
			// So, we are loading a KML script.
			// We extract the KML File URL with "content://" scheme (in the variable "filename"),
			// and we extract the folder URL with "content://" scheme (in the variable "szEmuDirectory"/"szRomDirectory" and "szCurrentContentDirectory")
			// which should contain the script and its dependencies like the includes, the images and the ROMs.
			win32_lstrcpyn(szFilePathTmp, lpFileName + _tcslen(documentScheme) * sizeof(TCHAR), MAX_PATH);
			TCHAR *filename = _tcschr(szFilePathTmp, _T('|'));
			if (filename)
				*filename = _T('\0');
			if (szFilePathTmp[0]) {
				// If szFilePathTmp is empty, this mean that the variable "szEmuDirectory", "szRomDirectory"
				// and "szCurrentContentDirectory" are set before that method, using the JSON settings embedded in the state file.
				win32_lstrcpyn(szEmuDirectory, szFilePathTmp, MAX_PATH);
#if EMUXX == 48
				win32_lstrcpyn(szRomDirectory, szFilePathTmp, MAX_PATH);
#endif
				SetCurrentDirectory(szFilePathTmp);
			}
		}
	}

	if (!forceNormalFile
	    && (szCurrentAssetDirectory || _tcsncmp(lpFileName, assetsPrefix, assetsPrefixLength) == 0)
	    && !foundDocumentScheme
	    && !urlContentSchemeFound) {
		// Loading a file from the Android asset folders (embedded in the app)
		TCHAR szFileName[MAX_PATH];
		AAsset *asset = NULL;
		szFileName[0] = _T('\0');
		// The path in the asset folders: an absolute one ("assets/calculators/MATHROM.BIN", a bundled
		// module ROM chosen in Port Settings, or a faceplate file the core joined to its folder) is
		// never relative to the current asset folder; MapFile() always sets one before opening.
		LPCTSTR assetPath = lpFileName + assetsPrefixLength * sizeof(TCHAR);
		if (_tcsncmp(lpFileName, assetsPrefix, assetsPrefixLength) != 0 && szCurrentAssetDirectory) {
			if (_tcslen(szCurrentAssetDirectory) + _tcslen(lpFileName) >= MAX_PATH)
				return (HANDLE) INVALID_HANDLE_VALUE;
			_tcscpy(szFileName, szCurrentAssetDirectory);
			_tcscat(szFileName, lpFileName);
			assetPath = szFileName;
		}
		asset = AAssetManager_open(assetManager, assetPath, AASSET_MODE_STREAMING);
#if COMMON_PHOTO_ASSET_MANAGER
		if (!asset) {
			// its folder of the one photo package (only the 71 reads it from here)
			char photoName[MAX_PATH];
			if (snprintf(photoName, sizeof(photoName), "f71/%s", assetPath) < (int) sizeof(photoName)) {
				pthread_mutex_lock(&photoLock);
				if (photoManager) asset = AAssetManager_open(photoManager, photoName, AASSET_MODE_STREAMING);
				pthread_mutex_unlock(&photoLock);
			}
		}
#endif
		if (asset) {
			HANDLE handle = malloc(sizeof(struct _HANDLE));
			memset(handle, 0, sizeof(struct _HANDLE));
			handle->handleType = HANDLE_TYPE_FILE_ASSET;
			handle->fileAsset = asset;
			return handle;
		}
	} else {
		// Loading a "normal" file
		// * either a file with the scheme "content://"
		// * or a file with a simple name but within the current folder (szCurrentContentDirectory)
		// * or a file with the scheme "file://". Deprecated not supported by Android >= 10.
		BOOL useOpenFileFromContentResolver = FALSE;
		int flags = O_RDWR;
		int fd = -1;
		struct flock lock;
		mode_t perm = S_IRUSR | S_IWUSR;

		if (GENERIC_READ == dwDesiredAccess)
			flags = O_RDONLY;
		else {
			if (GENERIC_WRITE == dwDesiredAccess)
				flags = O_WRONLY;
			else if (0 != ((GENERIC_READ | GENERIC_WRITE) & dwDesiredAccess))
				flags = O_RDWR;

			// Win32: CREATE_ALWAYS truncates an existing file; CREATE_NEW fails if it exists.
			if (CREATE_ALWAYS == dwCreationDisposition) flags |= O_CREAT | O_TRUNC;
			if (CREATE_NEW == dwCreationDisposition) flags |= O_CREAT | O_EXCL;
			// OPEN_ALWAYS opens the file, or makes it when it is missing (Save As to a new name)
			if (OPEN_ALWAYS == dwCreationDisposition) flags |= O_CREAT;
		}

		if (foundDocumentScheme) {
			TCHAR *filename = _tcsrchr(lpFileName, _T('|'));
			if (filename)
				lpFileName = filename + 1;
		}

#if COMMON_SAF_PATHS == COMMON_SAF_PATHS_CHILD_DIRECT
		if (treeChild) {
			fd = openFileInFolderFromContentResolver(lpFileName, szEmuDirectory, dwDesiredAccess);
			useOpenFileFromContentResolver = TRUE;
		} else
#endif
		if (urlContentSchemeFound) {
			// Case of an absolute file with the scheme "content://".
			fd = openFileFromContentResolver(lpFileName, dwDesiredAccess);
			useOpenFileFromContentResolver = TRUE;
			if (fd == -2) {
				FILE_LOGD("CreateFile() openFileFromContentResolver() %d", errno);
				securityExceptionOccured = TRUE;
			}
		} else if (szCurrentContentDirectory && !forceNormalFile) {
			// Case of a relative file to a folder with the scheme "content://".
			fd = openFileInFolderFromContentResolver(lpFileName, szCurrentContentDirectory,
			                                         dwDesiredAccess);
			useOpenFileFromContentResolver = TRUE;
			if (fd == -1) {
				FILE_LOGD("CreateFile() openFileFromContentResolver() %d", errno);
			}
		} else {
			// Case of an absolute file with the scheme "file://". Deprecated not supported by Android >= 10.
			TCHAR *urlFileSchemeFound = _tcsstr(lpFileName, _T("file://"));
			if (urlFileSchemeFound)
				lpFileName = urlFileSchemeFound + 7;
			fd = open(lpFileName, flags, perm);
			if (fd == -1) {
				FILE_LOGD("CreateFile() open() %d", errno);
			}
		}
		// A document of a provider is opened by Android with "w" or "rw", and neither empties it.
		// CREATE_ALWAYS replaces the file: without this a macro, object or program saved over a
		// longer file kept the end of the old one. (A provider without a real file refuses; then
		// the file is as the provider made it.)
		if (fd >= 0 && useOpenFileFromContentResolver && CREATE_ALWAYS == dwCreationDisposition
		    && GENERIC_READ != dwDesiredAccess)
			(void) ftruncate64(fd, 0);
		if (fd >= 0) {
			HANDLE handle = malloc(sizeof(struct _HANDLE));
			memset(handle, 0, sizeof(struct _HANDLE));
			handle->handleType = HANDLE_TYPE_FILE;
			handle->fileDescriptor = fd;
			handle->fileOpenFileFromContentResolver = useOpenFileFromContentResolver;
			return handle;
		}
	}
	FILE_LOGD("CreateFile() INVALID_HANDLE_VALUE");
	return (HANDLE) INVALID_HANDLE_VALUE;
}

char *dumpToHexAscii(char *buffer, int inputSize, int charWidth) {
	int numLines = 1 + inputSize / charWidth;
	char *hexAsciiDump = malloc(4 * inputSize + 3 * numLines + 10);
	unsigned char *pBuff = (unsigned char *) buffer;
	char *pDump = hexAsciiDump;
	for (int l = 0, n = 0; l < numLines; ++l) {
		*pDump++ = (char) '\t';
		for (int c = 0; c < charWidth && n + c < inputSize; ++c) {
			sprintf((char *const) pDump, "%02X ", pBuff[c]);
			pDump += 3;
		}
		for (int c = 0; c < charWidth && n + c < inputSize; ++c)
			*pDump++ = isprint(pBuff[c]) ? ((char *) pBuff)[c] : '.';
		*pDump++ = '\n';
		pBuff += charWidth;
		n += charWidth;
	}
	*pDump++ = '\0';
	return hexAsciiDump;
}

#if defined DEBUG_ANDROID_SERIAL
static void logSerialTransfer(const char *operation, HANDLE port, LPCVOID buffer, ssize_t count) {
	if (count <= 0) return;
	char *dump = dumpToHexAscii((char *)buffer, (int)count, 8);
	SERIAL_LOGD("%s(%p) -> %zd bytes\n%s", operation, port, count, dump);
	free(dump);
}
#endif

BOOL ReadFile(HANDLE file, LPVOID buffer, DWORD size, LPDWORD bytesRead, LPOVERLAPPED overlapped) {
	FILE_LOGD("ReadFile(%p, %p, %u)", file, buffer, size);
	ssize_t count = -1;
	if (file->handleType == HANDLE_TYPE_FILE) {
		count = read(file->fileDescriptor, buffer, size);
	} else if (file->handleType == HANDLE_TYPE_FILE_ASSET) {
		count = AAsset_read(file->fileAsset, buffer, size);
	} else if (file->handleType == HANDLE_TYPE_COM) {
		count = readSerialPort(file->commId, buffer, size);
#if defined DEBUG_ANDROID_SERIAL
		logSerialTransfer("ReadFile", file, buffer, count);
#endif
	}
	return win32TransferResult(count, bytesRead);
}

BOOL WriteFile(HANDLE file, LPCVOID buffer, DWORD size, LPDWORD bytesWritten, LPOVERLAPPED overlapped) {
	FILE_LOGD("WriteFile(%p, %p, %u)", file, buffer, size);
	ssize_t count = -1;
	if (file->handleType == HANDLE_TYPE_FILE) {
		count = write(file->fileDescriptor, buffer, size);
	} else if (file->handleType == HANDLE_TYPE_COM) {
		count = writeSerialPort(file->commId, (LPBYTE)buffer, size);
#if defined DEBUG_ANDROID_SERIAL
		logSerialTransfer("WriteFile", file, buffer, count);
#endif
		if (serialPortSlowDown)
			Sleep(4); // Seems to be needed else kermit/XSend packets do not fully reach the genuine calculator.
	}
	return win32TransferResult(count, bytesWritten);
}

DWORD
SetFilePointer(HANDLE hFile, LONG lDistanceToMove, PLONG lpDistanceToMoveHigh, DWORD dwMoveMethod) {
	FILE_LOGD("SetFilePointer(hFile: %p, lDistanceToMove: %d, dwMoveMethod: %d)", hFile,
	          lDistanceToMove, dwMoveMethod);
	int moveMode = FILE_BEGIN;
	if (dwMoveMethod == FILE_BEGIN)
		moveMode = SEEK_SET;
	else if (dwMoveMethod == FILE_CURRENT)
		moveMode = SEEK_CUR;
	else if (dwMoveMethod == FILE_END)
		moveMode = SEEK_END;
	int64_t distance = lpDistanceToMoveHigh
            ? (int64_t)(((uint64_t)(uint32_t)*lpDistanceToMoveHigh << 32) | (uint32_t)lDistanceToMove)
            : (int64_t)lDistanceToMove;
    int64_t pos = -1;
    if (hFile->handleType == HANDLE_TYPE_FILE)
        pos = lseek64(hFile->fileDescriptor, distance, moveMode);
    else if (hFile->handleType == HANDLE_TYPE_FILE_ASSET)
        pos = AAsset_seek64(hFile->fileAsset, distance, moveMode);
    if (pos < 0) return INVALID_SET_FILE_POINTER;
    if (lpDistanceToMoveHigh) *lpDistanceToMoveHigh = (LONG)((uint64_t)pos >> 32);
    errno = 0;
    return (DWORD)pos;
}

BOOL SetEndOfFile(HANDLE hFile) {
	FILE_LOGD("SetEndOfFile(hFile: %p)", hFile);
	if (hFile->handleType == HANDLE_TYPE_FILE_ASSET)
		return FALSE;
	off64_t currentPosition = lseek64(hFile->fileDescriptor, 0, SEEK_CUR);
    return currentPosition >= 0 && ftruncate64(hFile->fileDescriptor, currentPosition) == 0;
}

static off64_t fileLength(HANDLE file) {
	if (file->handleType == HANDLE_TYPE_FILE_ASSET)
		return AAsset_getLength64(file->fileAsset);
	if (file->handleType != HANDLE_TYPE_FILE) return -1;
	// Keep the seek-based size query for content providers.
	int fd = file->fileDescriptor;
	off64_t position = lseek64(fd, 0, SEEK_CUR);
	if (position < 0) return -1;
	off64_t length = lseek64(fd, 0, SEEK_END);
	if (length < 0 || lseek64(fd, position, SEEK_SET) < 0) return -1;
	return length;
}

DWORD GetFileSize(HANDLE hFile, LPDWORD lpFileSizeHigh) {
	off64_t length = fileLength(hFile);
	if (lpFileSizeHigh) *lpFileSizeHigh = length < 0 ? 0 : (DWORD)((uint64_t)length >> 32);
	return length < 0 ? INVALID_FILE_SIZE : (DWORD)length;
}

// The mapping handle and each view hold independent references to the file.
// This also keeps an asset buffer or a content provider's descriptor alive
// when the caller closes either handle before unmapping a view.
struct MappedView {
	HANDLE file;
	void *address;
	off64_t offset;
	size_t length;
	struct MappedView *next;
};

static struct MappedView *mappedViews;
static pthread_mutex_t mappingLock = PTHREAD_MUTEX_INITIALIZER;

static void retainFile(HANDLE file) {
	pthread_mutex_lock(&mappingLock);
	++file->extraFileRefs;
	pthread_mutex_unlock(&mappingLock);
}

static BOOL closeFileHandle(HANDLE file) {
	pthread_mutex_lock(&mappingLock);
	if (file->extraFileRefs) {
		--file->extraFileRefs;
		pthread_mutex_unlock(&mappingLock);
		return TRUE;
	}
	pthread_mutex_unlock(&mappingLock);

	if (file->handleType == HANDLE_TYPE_FILE_ASSET) {
		AAsset_close(file->fileAsset);
	} else {
		int result = file->fileOpenFileFromContentResolver
				? closeFileFromContentResolver(file->fileDescriptor)
				: close(file->fileDescriptor);
		if (result < 0) return FALSE;
	}
	free(file);
	return TRUE;
}

HANDLE CreateFileMapping(HANDLE file, LPSECURITY_ATTRIBUTES attributes, DWORD protect,
                         DWORD sizeHigh, DWORD sizeLow, LPCSTR name) {
	off64_t length = fileLength(file);
	uint64_t size = ((uint64_t)sizeHigh << 32) | sizeLow;
	if (length <= 0 || size > (uint64_t)length) return NULL;
	HANDLE mapping = calloc(1, sizeof(*mapping));
	if (!mapping) return NULL;
	mapping->handleType = HANDLE_TYPE_FILE_MAPPING;
	mapping->mappingFile = file;
	mapping->fileMappingSize = size ? size : (uint64_t)length;
	retainFile(file);
	return mapping;
}

// A view is usable only after the entire range has been read. Port2 saves
// have the same requirement. Positional I/O leaves the caller's cursor alone.
static BOOL transferView(const struct MappedView *view, BOOL writing) {
	int fd = view->file->fileDescriptor;
	BYTE *bytes = view->address;
	size_t done = 0;
	while (done < view->length) {
		size_t count = view->length - done;
		off64_t offset = view->offset + done;
		ssize_t n = writing ? pwrite64(fd, bytes + done, count, offset)
		                    : pread64(fd, bytes + done, count, offset);
		if (n < 0 && errno == EINTR) continue;
		if (n <= 0) return FALSE;
		done += n;
	}
	return TRUE;
}

LPVOID MapViewOfFile(HANDLE mapping, DWORD access, DWORD offsetHigh, DWORD offsetLow, SIZE_T length) {
	uint64_t offset = ((uint64_t)offsetHigh << 32) | offsetLow;
	if (offset >= mapping->fileMappingSize) return NULL;
	uint64_t remaining = mapping->fileMappingSize - offset;
	if (length > remaining || (!length && remaining > SIZE_MAX)) return NULL;

	struct MappedView *view = calloc(1, sizeof(*view));
	if (!view) return NULL;
	HANDLE file = mapping->mappingFile;
	view->file = file;
	view->offset = offset;
	view->length = length ? length : (size_t)remaining;
	if (file->handleType == HANDLE_TYPE_FILE_ASSET) {
		if (!(access & FILE_MAP_WRITE)) {
			const BYTE *buffer = AAsset_getBuffer(file->fileAsset);
			if (buffer && offset <= SIZE_MAX) view->address = (void *)(buffer + offset);
		}
	} else if (file->fileOpenFileFromContentResolver) {
		view->address = malloc(view->length);
		if (view->address && !transferView(view, FALSE)) {
			free(view->address);
			view->address = NULL;
		}
	} else {
		int prot = PROT_READ;
		// MAP_PRIVATE lets a RAW reader fix up links without changing the file.
		if ((access & FILE_MAP_WRITE) || access == FILE_MAP_COPY) prot |= PROT_WRITE;
		view->address = mmap64(NULL, view->length, prot, MAP_PRIVATE, file->fileDescriptor, view->offset);
		if (view->address == MAP_FAILED) view->address = NULL;
	}
	if (!view->address) {
		free(view);
		return NULL;
	}
	retainFile(file);
	pthread_mutex_lock(&mappingLock);
	view->next = mappedViews;
	mappedViews = view;
	pthread_mutex_unlock(&mappingLock);
	return view->address;
}

// Called with mappingLock held. The link also lets unmap unlink the view.
static struct MappedView **findView(LPCVOID address) {
	struct MappedView **link = &mappedViews;
	while (*link && (*link)->address != address) link = &(*link)->next;
	return link;
}

BOOL UnmapViewOfFile(LPCVOID address) {
	pthread_mutex_lock(&mappingLock);
	struct MappedView **link = findView(address);
	struct MappedView *view = *link;
	if (view) *link = view->next;
	pthread_mutex_unlock(&mappingLock);
	if (!view) return FALSE;

	HANDLE file = view->file;
	BOOL success = TRUE;
	if (file->handleType != HANDLE_TYPE_FILE_ASSET) {
		if (file->fileOpenFileFromContentResolver)
			free(view->address);
		else
			success = munmap(view->address, view->length) == 0;
	}
	free(view);
	return closeFileHandle(file) && success;
}

// Write-back is explicit, even for a writable mapping (Emu48+ Port2).
BOOL SaveMapViewToFile(LPCVOID address) {
	pthread_mutex_lock(&mappingLock);
	const struct MappedView *view = *findView(address);
	BOOL success = view && (view->file->handleType == HANDLE_TYPE_FILE_ASSET || transferView(view, TRUE));
	pthread_mutex_unlock(&mappingLock);
	return success;
}

extern int jniDetachCurrentThread(void);
#include "win32-sync.inc"

DWORD ResumeThread(HANDLE hThread) {
	THREAD_LOGD("ResumeThread()");
	//TODO
	return 0;
}

BOOL SetThreadPriority(HANDLE hThread, int nPriority) {
	THREAD_LOGD("SetThreadPriority()");
//	if(hThread->handleType == HANDLE_TYPE_THREAD) {
//		int policy;
//		struct sched_param param;
//		int result = pthread_getschedparam(hThread->threadId, &policy, &param);
//		if(nPriority == THREAD_PRIORITY_HIGHEST) {
//			param.sched_priority = sched_get_priority_min(policy);
//			param.sched_priority = sched_get_priority_max(policy);
//		}
//		result = pthread_setschedparam(hThread->threadId, policy, &param);
//      // THIS DOES NOT WORK WITH ANDROID!
//		return TRUE;
//	}
	return FALSE;
}


BOOL WINAPI CloseHandle(HANDLE hObject) {
	FILE_LOGD("CloseHandle(hObject: %p)", hObject);
	if (!hObject)
		return FALSE;
	//https://msdn.microsoft.com/en-us/9b84891d-62ca-4ddc-97b7-c4c79482abd9
	// Can be a thread/event/file handle!
	switch (hObject->handleType) {
		case HANDLE_TYPE_FILE:
		case HANDLE_TYPE_FILE_ASSET:
			return closeFileHandle(hObject);
		case HANDLE_TYPE_FILE_MAPPING: {
			HANDLE file = hObject->mappingFile;
			free(hObject);
			return closeFileHandle(file);
		}
		case HANDLE_TYPE_EVENT:
			closeEvent(hObject);
			return TRUE;
		case HANDLE_TYPE_THREAD:
			closeThread(hObject);
			return TRUE;
		case HANDLE_TYPE_COM: {
			SERIAL_LOGD("CloseHandle(hObject: %p) for HANDLE_TYPE_COM", hObject);

			closeSerialPort(hObject->commId);
			hObject->commId = 0;

			hObject->handleType = HANDLE_TYPE_INVALID;
			if (hObject->commState) {
				free(hObject->commState);
				hObject->commState = NULL;
			}
			if (hObject->commEvent) {
				CloseHandle(hObject->commEvent);
				hObject->commEvent = NULL;
			}
			if (hObject->commIndex != -1) {
				pthread_mutex_lock(&commsLock);
				comms[hObject->commIndex] = NULL;
				pthread_mutex_unlock(&commsLock);
			}
			free(hObject);
			return TRUE;
		}
		default:
			break;
	}
	return FALSE;
}

void Sleep(int ms) {
	if (ms == 0) {
		// Because sched_yield() does not seem to work with Android, try to increase the pause duration,
		// hoping to switch to the others thread (WorkerThread).
		ms = 1;
	}
	sched_yield();
	time_t seconds = ms / 1000;
	long milliseconds = ms - 1000 * seconds;
	struct timespec timeOut, remains;
	timeOut.tv_sec = seconds;
	timeOut.tv_nsec = milliseconds * 1000000;
	nanosleep(&timeOut, &remains);
}

BOOL QueryPerformanceFrequency(PLARGE_INTEGER l) {
	//https://msdn.microsoft.com/en-us/library/windows/desktop/ms644904(v=vs.85).aspx
	l->QuadPart = 10000000; // Counts per second (here: 10MHz)
	return TRUE;
}

BOOL QueryPerformanceCounter(PLARGE_INTEGER l) {
	struct timespec /*{
        time_t   tv_sec;
        long     tv_nsec;
    } */ time;
	clock_gettime(CLOCK_MONOTONIC, &time);
	l->QuadPart = (uint64_t) (time.tv_sec * 10000000ULL) + (uint64_t) (time.tv_nsec / 100ULL); // Number of counts
	return TRUE;
}

extern CRITICAL_SECTION csGDILock;

// ---------------------------------------------------------------------------------------------------------------
// The finished picture. The emulator paints one of four buffers (picture-swap.h); when it lets go of the drawing
// lock (csGDILock) after painting, that buffer becomes the latest picture and another one takes its place, with the
// rectangles painted meanwhile copied into it. The view takes the latest picture from the small lock of
// picture-swap.c: it never waits for, nor takes, the drawing lock, so a long repaint (or anything else holding the
// lock) cannot keep it from showing the newest finished picture.
// ---------------------------------------------------------------------------------------------------------------
static PictureSwap gPictures = PICTURE_SWAP_INITIALIZER;
static volatile int gPicturesLive = 0;
static AndroidPictureCopy gPictureCopy = NULL;
static AndroidPictureNotify gPictureNotify = NULL;
static int gdiDepth = 0;			// how often the thread that holds csGDILock took it; guarded by csGDILock

void AndroidPicturesStart(int width, int height, AndroidPictureCopy copy, AndroidPictureNotify notify) {
	picture_init(&gPictures, width, height);
	gPictureCopy = copy;
	gPictureNotify = notify;
	gPicturesLive = 1;
}

void AndroidPicturesStop(void) {
	gPicturesLive = 0;
}

// The bitmap the emulator paints: the back buffer while the picture buffers are in use.
static jobject gPictureBitmaps[PICTURE_COUNT];
static jobject paintBitmap(void) {
	int back = AndroidPictureBack();
	return back >= 0 && gPictureBitmaps[back] ? gPictureBitmaps[back] : bitmapMainScreen;
}

// What the emulator painted into the back buffer.
void AndroidPictureDamage(int left, int top, int right, int bottom) {
	if (gPicturesLive) picture_damage(&gPictures, left, top, right, bottom);
}

// The view: the latest finished picture (a buffer number, -1 when none yet). No drawing lock here, by design.
int AndroidPictureAcquire(void) {
	return gPicturesLive ? picture_acquire(&gPictures) : -1;
}

// The buffer the emulator paints into, -1 when the buffers are not in use.
int AndroidPictureBack(void) {
	return gPicturesLive ? picture_back(&gPictures) : -1;
}

// The emulator let go of the drawing lock: what it painted is a finished picture. Returns 1 when one was published.
static int publishPicture(void) {
	PictureCatchUp catchUp;
	if (!gPicturesLive || !picture_publish(&gPictures, &catchUp)) return 0;
	if (gPictureCopy && !picture_rect_empty(&catchUp.rect)) gPictureCopy(catchUp.from, catchUp.to, &catchUp.rect);
	return 1;
}

void InitializeCriticalSection(CRITICAL_SECTION *lpCriticalSection) {
	pthread_mutexattr_t Attr;
	pthread_mutexattr_init(&Attr);
	pthread_mutexattr_settype(&Attr, PTHREAD_MUTEX_RECURSIVE);
	pthread_mutex_init(lpCriticalSection, &Attr);
	if (lpCriticalSection == &csGDILock) gdiDepth = 0;
}

void DeleteCriticalSection(CRITICAL_SECTION *lpCriticalSection) {
	pthread_mutex_destroy(lpCriticalSection);
}

void EnterCriticalSection(CRITICAL_SECTION *lock) {
	pthread_mutex_lock(lock);
	if (lock == &csGDILock) gdiDepth++;
}

void LeaveCriticalSection(CRITICAL_SECTION *lock) {
	int published = 0, held = 0;
	if (lock == &csGDILock) {
		if (gdiDepth > 0) gdiDepth--;
		if (gdiDepth == 0) {
			held = gPicturesLive && COMMON_PICTURE_HOLD();
			if (!held) published = publishPicture();	// the outermost release: a finished repaint
		}
	}
	pthread_mutex_unlock(lock);
	if (held) COMMON_PICTURE_HELD();
	if (published && gPictureNotify) gPictureNotify();	// the view draws the new picture
}

DWORD GetPrivateProfileString(LPCTSTR lpAppName, LPCTSTR lpKeyName, LPCTSTR lpDefault,
                              LPTSTR lpReturnedString, DWORD nSize, LPCTSTR lpFileName) {
	//TODO
#ifdef UNICODE
	wcsncpy(lpReturnedString, lpDefault, nSize);
#else
	strncpy(lpReturnedString, lpDefault, nSize);
#endif
	return 0;
}

UINT GetPrivateProfileInt(LPCTSTR lpAppName, LPCTSTR lpKeyName, INT nDefault, LPCTSTR lpFileName) {
	//TODO
	return (UINT) nDefault;
}

BOOL WritePrivateProfileString(LPCTSTR lpAppName, LPCTSTR lpKeyName, LPCTSTR lpString,
                               LPCTSTR lpFileName) {
	//TODO
	return 0;
}

HGLOBAL WINAPI GlobalAlloc(UINT uFlags, SIZE_T dwBytes) {
	return malloc(dwBytes);
}

LPVOID WINAPI GlobalLock(HGLOBAL hMem) {
	return hMem;
}

BOOL WINAPI GlobalUnlock(HGLOBAL hMem) {
	return TRUE;
}

HGLOBAL WINAPI GlobalFree(HGLOBAL hMem) {
	free(hMem);
	return NULL;
}

BOOL GetOpenFileName(LPOPENFILENAME openFilename) {
	if (openFilename) {
		if (currentDialogBoxMode == DialogBoxMode_OPEN_MACRO) {
			openFilename->nMaxFile = MAX_PATH;
			openFilename->nFileExtension = 1;
			//openFilename->lpstrFile = getSaveObjectFilenameResult;
			_tcsncpy(openFilename->lpstrFile, getSaveObjectFilenameResult, openFilename->nMaxFile);
			return TRUE;
		}
	}
	return FALSE;
}

TCHAR getSaveObjectFilenameResult[MAX_PATH];

BOOL GetSaveFileName(LPOPENFILENAME openFilename) {
	if (openFilename) {
		if (currentDialogBoxMode == DialogBoxMode_SET_USRPRG32
		    || currentDialogBoxMode == DialogBoxMode_SET_USRPRG42
		    || currentDialogBoxMode == DialogBoxMode_SAVE_MACRO) {
			openFilename->nMaxFile = MAX_PATH;
			openFilename->nFileExtension = 1;
			//openFilename->lpstrFile = getSaveObjectFilenameResult;
			_tcsncpy(openFilename->lpstrFile, getSaveObjectFilenameResult, openFilename->nMaxFile);
			return TRUE;
		}
	}
	return FALSE;
}

static HBITMAP DecodeBMPIcon(LPBYTE imageBuffer, size_t imageSize) {
	// Only uncompressed 32-bit RGBA icon images are supported. The pixel loop
	// below reads and writes four bytes per pixel, so anything else is rejected.
	if (imageSize < sizeof(BITMAPINFOHEADER))
		return NULL;

	LPBITMAPINFO pBmi = (LPBITMAPINFO) imageBuffer;
	if (pBmi->bmiHeader.biSize != sizeof(BITMAPINFOHEADER)
	    || pBmi->bmiHeader.biBitCount != 32
	    || pBmi->bmiHeader.biCompression != BI_RGB)
		return NULL;

	// An icon's height counts both the XOR image and the AND mask.
	LONG width = pBmi->bmiHeader.biWidth;
	LONG height = pBmi->bmiHeader.biHeight / 2;
	if (width <= 0 || width > 256 || height <= 0 || height > 256)
		return NULL;

	size_t stride = (size_t) width * 4;
	size_t pixelsSize = stride * (size_t) height;
	size_t dwFileSize = sizeof(BITMAPINFOHEADER) + pixelsSize;
	if (imageSize < dwFileSize)
		return NULL;

	pBmi->bmiHeader.biHeight = height;
	pBmi->bmiHeader.biSizeImage = (DWORD) pixelsSize;
	pBmi->bmiHeader.biClrUsed = 0;

	HBITMAP hBitmap = CreateDIBitmap(hWindowDC, &pBmi->bmiHeader, CBM_INIT, imageBuffer, pBmi,
	                                 DIB_RGB_COLORS);
	if (hBitmap && hBitmap->bitmapBits) {
		// Inverse the height
		BYTE *source = imageBuffer + dwFileSize - stride;
		BYTE *destination = hBitmap->bitmapBits;
		for (LONG y = 0; y < height; ++y) {
			for (LONG x = 0; x < width; ++x) {
				BYTE *sourcePixel = source + (x << 2);
				BYTE *destinationPixel = destination + (x << 2);
				destinationPixel[0] = sourcePixel[2];
				destinationPixel[1] = sourcePixel[1];
				destinationPixel[2] = sourcePixel[0];
				destinationPixel[3] = sourcePixel[3];
			}
			source -= stride;
			destination += stride;
		}
	}
	return hBitmap;
}

static HBITMAP DecodePNGIcon(LPBYTE imageBuffer, size_t imageSize) {
	HBITMAP hBitmap = NULL;
	UINT uWidth, uHeight;
	LPBYTE pbyImage = NULL;
	UINT uError = lodepng_decode_memory(&pbyImage, &uWidth, &uHeight, imageBuffer, imageSize,
	                                    LCT_RGBA, 8);
	if (uError == 0) {
		BITMAPINFO bmi;
		ZeroMemory(&bmi, sizeof(bmi));            // init bitmap info
		bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
		bmi.bmiHeader.biWidth = (LONG) uWidth;
		bmi.bmiHeader.biHeight = (LONG) uHeight;
		bmi.bmiHeader.biPlanes = 1;
		bmi.bmiHeader.biBitCount = 32;            // create a true color DIB
		bmi.bmiHeader.biCompression = BI_RGB;

		// bitmap dimensions
		LONG stride = (((bmi.bmiHeader.biWidth * bmi.bmiHeader.biBitCount) + 31) / 32 * 4);
		bmi.bmiHeader.biSizeImage = (DWORD) (stride * bmi.bmiHeader.biHeight);

		// allocate buffer for pixels
		LPBYTE pbyPixels;                        // BMP buffer
		hBitmap = CreateDIBSection(hWindowDC, &bmi, DIB_RGB_COLORS, (VOID **) &pbyPixels, NULL, 0);
		if (hBitmap)
			memcpy(pbyPixels, pbyImage, bmi.bmiHeader.biSizeImage);
	}

	if (pbyImage != NULL)
		free(pbyImage);
	return hBitmap;
}

// ICO (file format) https://en.wikipedia.org/wiki/ICO_(file_format)
#define MAX_ICON_FILE_SIZE (4u << 20)
// https://docs.microsoft.com/en-us/previous-versions/ms997538(v=msdn.10)
typedef struct {
	WORD idReserved;
	WORD idType;
	WORD idCount;
} ICONDIR, *LPICONDIR;
typedef struct ICONDIRENTRY {
	BYTE bWidth; // Specifies image width in pixels. Can be any number between 0 and 255. Value 0 means image width is 256 pixels.
	BYTE bHeight; // Specifies image height in pixels. Can be any number between 0 and 255. Value 0 means image height is 256 pixels.
	BYTE bColorCount; // Specifies number of colors in the color palette. Should be 0 if the image does not use a color palette.
	BYTE bReserved; // Reserved. Should be 0.
	WORD wPlanes; // In ICO format: Specifies color planes. Should be 0 or 1.
	WORD wBitCount; // In ICO format: Specifies bits per pixel.
	DWORD dwBytesInRes; // Specifies the size of the image's data in bytes
	DWORD dwImageOffset; // Specifies the offset of BMP or PNG data from the beginning of the ICO/CUR file
} ICONDIRENTRY, *LPICONDIRENTRY;

typedef struct {
	BITMAPINFOHEADER icHeader;      // DIB header
	RGBQUAD icColors[1];   // Color table
	BYTE icXOR[1];      // DIB bits for XOR mask
	BYTE icAND[1];      // DIB bits for AND mask
} ICONIMAGE, *LPICONIMAGE;

// Pick the largest, then deepest, icon entry whose image data lies inside
// the file. Returns -1 when no entry is usable. Kept free of I/O so that a
// host test can exercise it.
static int IcoPickEntry(const ICONDIRENTRY *entries, int count, DWORD fileSize) {
	int maxWidth = -1, maxHeight = -1, maxBitPerPixel = -1, maxIconIndex = -1;
	for (int i = 0; i < count; ++i) {
		const ICONDIRENTRY *iconHeader = &entries[i];
		if (iconHeader->dwBytesInRes == 0 || iconHeader->dwImageOffset > fileSize
		    || iconHeader->dwBytesInRes > fileSize - iconHeader->dwImageOffset)
			continue;
		int width = iconHeader->bWidth == 0 ? 256 : iconHeader->bWidth;
		int height = iconHeader->bHeight == 0 ? 256 : iconHeader->bHeight;
		// Prefer the largest area, then the deepest color. (The old test needed
		// a strictly deeper entry, so a 256 px icon never beat a 16 px one.)
		if (width * height > maxWidth * maxHeight
		    || (width * height == maxWidth * maxHeight && iconHeader->wBitCount > maxBitPerPixel)) {
			maxWidth = width;
			maxHeight = height;
			maxBitPerPixel = iconHeader->wBitCount;
			maxIconIndex = i;
		}
	}
	return maxIconIndex;
}

HANDLE LoadImage(HINSTANCE hInst, LPCSTR name, UINT type, int cx, int cy, UINT fuLoad) {

	HANDLE hIconFile = CreateFile(name, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0,
	                              NULL);
	if (hIconFile == INVALID_HANDLE_VALUE)
		return NULL;

	// Icons come from KML folders the user picks, so every size and offset
	// in the file is checked against the file itself before it is used.
	DWORD fileSizeHigh = 0;
	DWORD fileSize = GetFileSize(hIconFile, &fileSizeHigh);
	if (fileSize == INVALID_FILE_SIZE || fileSizeHigh != 0 || fileSize > MAX_ICON_FILE_SIZE) {
		CloseHandle(hIconFile);
		return NULL;
	}

	ICONDIR fileHeader;
	DWORD nNumberOfBytesToRead = 0;
	if (ReadFile(hIconFile, &fileHeader, sizeof(ICONDIR), &nNumberOfBytesToRead, NULL) == FALSE ||
	    sizeof(ICONDIR) != nNumberOfBytesToRead || fileHeader.idCount == 0) {
		CloseHandle(hIconFile);
		return NULL;
	}

	size_t iconsBufferSize = fileHeader.idCount * sizeof(ICONDIRENTRY);
	if (sizeof(ICONDIR) + iconsBufferSize > fileSize) {
		CloseHandle(hIconFile);
		return NULL;
	}
	ICONDIRENTRY *iconHeaderArray = malloc(iconsBufferSize);
	nNumberOfBytesToRead = 0;
	if (iconHeaderArray == NULL ||
	    ReadFile(hIconFile, iconHeaderArray, iconsBufferSize, &nNumberOfBytesToRead, NULL) ==
	    FALSE || iconsBufferSize != nNumberOfBytesToRead) {
		CloseHandle(hIconFile);
		free(iconHeaderArray);
		return NULL;
	}

	int maxIconIndex = IcoPickEntry(iconHeaderArray, fileHeader.idCount, fileSize);
	if (maxIconIndex == -1) {
		CloseHandle(hIconFile);
		free(iconHeaderArray);
		return NULL;
	}

	DWORD dwBytesInRes = iconHeaderArray[maxIconIndex].dwBytesInRes;
	DWORD dwImageOffset = iconHeaderArray[maxIconIndex].dwImageOffset;
	free(iconHeaderArray);
	LPBYTE iconBuffer = malloc(dwBytesInRes);
	if (iconBuffer == NULL) {
		CloseHandle(hIconFile);
		return NULL;
	}

	SetFilePointer(hIconFile, dwImageOffset, 0, FILE_BEGIN);
	if (ReadFile(hIconFile, iconBuffer, dwBytesInRes, &nNumberOfBytesToRead, NULL) == FALSE ||
	    dwBytesInRes != nNumberOfBytesToRead) {
		CloseHandle(hIconFile);
		free(iconBuffer);
		return NULL;
	}
	CloseHandle(hIconFile);

	HBITMAP icon = NULL;
	if (dwBytesInRes >= 8 && memcmp(iconBuffer, "\x89PNG\r\n\x1a\n", 8) == 0)
		// It is a PNG image
		icon = DecodePNGIcon(iconBuffer, dwBytesInRes);
	else
		// It is a BMP image
		icon = DecodeBMPIcon(iconBuffer, dwBytesInRes);

	free(iconBuffer);

	if (!icon)
		return NULL;

	HANDLE handle = malloc(sizeof(struct _HANDLE));
	memset(handle, 0, sizeof(struct _HANDLE));
	handle->handleType = HANDLE_TYPE_ICON;
	handle->icon = icon;
	return handle;
}


LPARAM itemData[MAX_ITEMDATA];
int itemDataCount = 0;
static size_t labelsLength;   // of the list in labels: every label followed by a TAB
int selItemDataIndex[MAX_ITEMDATA];
int selItemDataCount = 0;
TCHAR labels[MAX_LABEL_SIZE];

void ResetProgramList(void) {
	itemDataCount = 0;
	labelsLength = 0;
	labels[0] = 0;
}

LRESULT SendMessage(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam) {
	//TODO
	if (currentDialogBoxMode == DialogBoxMode_GET_USRPRG32
	    || currentDialogBoxMode == DialogBoxMode_GET_USRPRG42
	    || currentDialogBoxMode == DialogBoxMode_SET_USRPRG32
	    || currentDialogBoxMode == DialogBoxMode_SET_USRPRG42) {
		if (Msg == LB_ADDSTRING) {
			// The text is copied at once, as a list box does: the program list of the HP-32S builds
			// every label in one buffer, and a pointer kept until the end showed the last label
			// (or what was left of the stack) on every line.
			size_t length = lParam ? _tcslen((LPCTSTR) lParam) : 0;
			if (itemDataCount >= MAX_ITEMDATA || labelsLength + length + 2 > MAX_LABEL_SIZE)
				return -1; // LB_ERR
			memcpy(labels + labelsLength, (LPCTSTR) lParam, length * sizeof(TCHAR));
			labelsLength += length;
			labels[labelsLength++] = 9; // Separator (TAB)
			labels[labelsLength] = 0;
			return itemDataCount++;
		} else if (Msg == LB_SETITEMDATA && wParam < MAX_ITEMDATA) {
			itemData[wParam] = lParam;
		} else if (Msg == LB_GETITEMDATA && wParam < MAX_ITEMDATA) {
			return itemData[wParam];
		} else if (Msg == LB_GETCOUNT) {
			return itemDataCount;
		} else if (Msg == LB_GETSELCOUNT) {
			return selItemDataCount;
		} else if (Msg == LB_GETSEL && wParam < itemDataCount && wParam < MAX_ITEMDATA) {
			return selItemDataIndex[wParam];
		}
	}
	if (Msg == WM_SETICON && wParam == ICON_BIG) {
		if (lParam != NULL) {
			HANDLE hIcon = (HANDLE) lParam;
			if (hIcon->handleType == HANDLE_TYPE_ICON && hIcon->icon != NULL) {
				HBITMAP icon = hIcon->icon;
				if (icon && icon->bitmapInfoHeader && icon->bitmapBits)
					setKMLIcon(icon->bitmapInfoHeader->biWidth, icon->bitmapInfoHeader->biHeight,
					           icon->bitmapBits, icon->bitmapInfoHeader->biSizeImage);
			}
		} else {
			setKMLIcon(0, 0, NULL, 0);
		}
	}
	return NULL;
}

BOOL PostMessage(HWND handleWindow, UINT Msg, WPARAM wParam, LPARAM lParam) {
	//TODO
	if (handleWindow == hWnd && Msg == WM_COMMAND) {
		int menuCommand = (int) ((wParam & 0xffff) - 40000);
		LOGD("Menu Item %d", menuCommand);
		sendMenuItemCommand(menuCommand);
	}
	return NULL;
}


#if COMMON_ANDROID_DIALOGS
// The title of a box by its icon (EXMSGBOX.C of the Windows program): a caller that passes the title of the
// document (szTitle: "Untitled" for a new calculator) or none gets this one and not the name of the document
static LPCTSTR IconCaption(int flags) {
	if (flags & (MB_ICONSTOP | MB_ICONERROR)) return "Error";
	if (flags & MB_ICONQUESTION) return "Question";
	if (flags & (MB_ICONEXCLAMATION | MB_ICONWARNING)) return "Warning";
	if (flags & MB_ICONINFORMATION) return "Information";
	return COMMON_APP_NAME;
}
#endif

// of this thread: how often a caller has reported a failure by a beep and by a message
__thread unsigned int beepsAndMessages[2];

int MessageBox(HANDLE h, LPCTSTR szMessage, LPCTSTR title, int flags) {
	++beepsAndMessages[1];
#if COMMON_ANDROID_DIALOGS
	if (title == NULL || title[0] == 0 || title == szTitle || (szTitle != NULL && strcmp(title, szTitle) == 0))
		title = IconCaption(flags);
	if (flags & MB_YESNO) {
		// a question blocks until it is answered: not on the UI thread (the main thread)
		if (gettid() != getpid()) {
			int answer = AndroidAskQuestion(title, szMessage);
			if (answer >= 0) return answer ? IDYES : IDNO;
		}
		return IDOK;
	}
	// the report of the program loader: a dialog that waits for its OK, not a toast
	if (gettid() != getpid() && AndroidShowMessage(title, szMessage)) return IDOK;
#else
	if (flags & MB_YESNO) {
		return IDOK;
	}
#endif

	return showAlert(szMessage, flags);
}

DWORD timeGetTime(void) {
	// WinMM timestamps are monotonic milliseconds, not wall-clock seconds.
	// The calculator timers use this to schedule their next tick.
	return (DWORD) GetTickCount64();
}

BOOL GetSystemPowerStatus(LPSYSTEM_POWER_STATUS status) {
	status->ACLineStatus = AC_LINE_ONLINE;
	return TRUE;
}


// Wave API

#if defined NEW_WIN32_SOUND_ENGINE
// this callback handler is called every time a buffer finishes playing
void bqPlayerCallback(SLAndroidSimpleBufferQueueItf bq, void *context) {
	WAVE_OUT_LOGD("waveOut bqPlayerCallback() bEnableSlow:%d, bKeySlow: %d, bSoundSlow: %d", bEnableSlow, bKeySlow, bSoundSlow);

	HWAVEOUT hwo = context;
	LPWAVEHDR pWaveHeaderNextToRead = NULL;

	pthread_mutex_lock(&hwo->audioEngineLock);
	if (hwo->pWaveHeaderNextToRead) {
		pWaveHeaderNextToRead = hwo->pWaveHeaderNextToRead;
		hwo->pWaveHeaderNextToRead = hwo->pWaveHeaderNextToRead->lpNext;
		if(!hwo->pWaveHeaderNextToRead) {
			hwo->pWaveHeaderNextToWrite = NULL;
		}
	}
	pthread_mutex_unlock(&hwo->audioEngineLock);

	if(pWaveHeaderNextToRead) {
		PostThreadMessage(hwo->dwCallback, MM_WOM_DONE, hwo, pWaveHeaderNextToRead);
	} else {
		WAVE_OUT_LOGD("waveOut bqPlayerCallback() Nothing to play?");
	}

	WAVE_OUT_LOGD("bqPlayerCallback() before sem_post() +1");
	sem_post(&hwo->waveOutLock); // Increment
	WAVE_OUT_LOGD("bqPlayerCallback() after sem_post() +1");
}
#else

void onPlayerDone(HWAVEOUT hwo) {
	WAVE_OUT_LOGD("waveOut onPlayerDone()");
	//PostThreadMessage(0, MM_WOM_DONE, hwo, hwo->pWaveHeaderNext);
	// Artificially replace the post message MM_WOM_DONE
	bSoundSlow = FALSE;            // no sound slow down
	bEnableSlow = TRUE;            // reenable CPU slow down possibility
}

// this callback handler is called every time a buffer finishes playing
void bqPlayerCallback(SLAndroidSimpleBufferQueueItf bq, void *context) {
	WAVE_OUT_LOGD("waveOut bqPlayerCallback()");
	HWAVEOUT hwo = context;
	// waveOutWrite() adds to this list on the thread of the emulator
	pthread_mutex_lock(&hwo->audioEngineLock);
	if (hwo->pWaveHeaderNext != NULL) {
		LPWAVEHDR pWaveHeaderNext = hwo->pWaveHeaderNext->lpNext;
		free(hwo->pWaveHeaderNext->lpData);
		free(hwo->pWaveHeaderNext);
		hwo->pWaveHeaderNext = pWaveHeaderNext;
		if (pWaveHeaderNext != NULL) {
			WAVE_OUT_LOGD("waveOut bqPlayerCallback() bqPlayerBufferQueue->Enqueue");
			SLresult result = (*hwo->bqPlayerBufferQueue)->Enqueue(hwo->bqPlayerBufferQueue,
			                                                       pWaveHeaderNext->lpData,
			                                                       pWaveHeaderNext->dwBufferLength);
			if (SL_RESULT_SUCCESS != result) {
				WAVE_OUT_LOGD("waveOut bqPlayerCallback() Enqueue Error %d", result);
				onPlayerDone(hwo);
				// Error
//                return;
			}
//            return;
		} else {
			WAVE_OUT_LOGD("waveOut bqPlayerCallback() Nothing next, so, this is the end");
			onPlayerDone(hwo);
		}
	} else {
		WAVE_OUT_LOGD("waveOut bqPlayerCallback() Nothing to play? So, this is the end");
		onPlayerDone(hwo);
	}
	pthread_mutex_unlock(&hwo->audioEngineLock);
}

// Timer to replace the missing bqPlayerCallback
void onPlayerDoneTimerCallback(void *context) {
	WAVE_OUT_LOGD("waveOut onPlayerDoneTimerCallback()");
	HWAVEOUT hwo = context;
	onPlayerDone(hwo);

	//TODO May be needed if an attached occurs in the future
	//jniDetachCurrentThread();
}

#endif

MMRESULT waveOutOpen(LPHWAVEOUT phwo, UINT uDeviceID, LPCWAVEFORMATEX pwfx, DWORD_PTR dwCallback,
                     DWORD_PTR dwInstance, DWORD fdwOpen) {
	WAVE_OUT_LOGD("waveOutOpen()");

	HWAVEOUT handle = (HWAVEOUT) malloc(sizeof(struct _HWAVEOUT));
	memset(handle, 0, sizeof(struct _HWAVEOUT));
	handle->pwfx = (WAVEFORMATEX *) pwfx;
	handle->uDeviceID = uDeviceID;
	handle->dwCallback = dwCallback;

	SLresult result;

	// create engine
	result = slCreateEngine(&handle->engineObject, 0, NULL, 0, NULL, NULL);
	//_ASSERT(SL_RESULT_SUCCESS == result);
	if (result != SL_RESULT_SUCCESS) {
		WAVE_OUT_LOGD("waveOutOpen() slCreateEngine error: %d", result);
		waveOutClose(handle);
		return MMSYSERR_ERROR;
	}

	// realize the engine
	result = (*handle->engineObject)->Realize(handle->engineObject, SL_BOOLEAN_FALSE);
	if (result != SL_RESULT_SUCCESS) {
		WAVE_OUT_LOGD("waveOutOpen() engineObject->Realize error: %d", result);
		waveOutClose(handle);
		return MMSYSERR_ERROR;
	}

	// get the engine interface, which is needed in order to create other objects
	result = (*handle->engineObject)->GetInterface(handle->engineObject, SL_IID_ENGINE,
	                                               &handle->engineEngine);
	if (result != SL_RESULT_SUCCESS) {
		WAVE_OUT_LOGD("waveOutOpen() engineObject->GetInterface error: %d", result);
		waveOutClose(handle);
		return MMSYSERR_ERROR;
	}

	// create output mix, with environmental reverb specified as a non-required interface
	const SLInterfaceID ids[1] = {SL_IID_ENVIRONMENTALREVERB};
	const SLboolean req[1] = {SL_BOOLEAN_FALSE};
	result = (*handle->engineEngine)->CreateOutputMix(handle->engineEngine,
	                                                  &handle->outputMixObject, 1, ids, req);
	if (result != SL_RESULT_SUCCESS) {
		WAVE_OUT_LOGD("waveOutOpen() engineObject->CreateOutputMix error: %d", result);
		waveOutClose(handle);
		return MMSYSERR_ERROR;
	}
	// realize the output mix
	result = (*handle->outputMixObject)->Realize(handle->outputMixObject, SL_BOOLEAN_FALSE);
	if (result != SL_RESULT_SUCCESS) {
		WAVE_OUT_LOGD("waveOutOpen() outputMixObject->Realize error: %d", result);
		waveOutClose(handle);
		return MMSYSERR_ERROR;
	}
	// configure audio source
	SLDataLocator_AndroidSimpleBufferQueue loc_bufq = {
			SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE,   // locatorType
#if defined NEW_WIN32_SOUND_ENGINE
			//1                                          // numBuffers
			//2                                          // numBuffers
			20                                          // numBuffers
#else
			20                                          // numBuffers
#endif
	};
	SLDataFormat_PCM format_pcm = {
			SL_DATAFORMAT_PCM,             // formatType
			1,                             // numChannels
			SL_SAMPLINGRATE_8,             // samplesPerSec
			SL_PCMSAMPLEFORMAT_FIXED_16,   // bitsPerSample
			SL_PCMSAMPLEFORMAT_FIXED_16,   // containerSize
			SL_SPEAKER_FRONT_CENTER,       // channelMask
			SL_BYTEORDER_LITTLEENDIAN      // endianness
	};
	/*
	 * Enable Fast Audio when possible:  once we set the same rate to be the native, fast audio path
	 * will be triggered
	 */
	format_pcm.samplesPerSec = pwfx->nSamplesPerSec * 1000;       //sample rate in mili second
	format_pcm.bitsPerSample = pwfx->wBitsPerSample;
	format_pcm.containerSize = pwfx->wBitsPerSample;
	format_pcm.numChannels = pwfx->nChannels;

	SLDataSource audioSrc = {
			&loc_bufq,   // pLocator
			&format_pcm  // pFormat
	};

	// configure audio sink
	SLDataLocator_OutputMix loc_outmix = {
			SL_DATALOCATOR_OUTPUTMIX, // locatorType
			handle->outputMixObject           // outputMix
	};
	SLDataSink audioSnk = {
			&loc_outmix,  // pLocator
			NULL          // pFormat
	};

	/*
	 * create audio player:
	 *     fast audio does not support when SL_IID_EFFECTSEND is required, skip it
	 *     for fast audio case
	 */
	const SLInterfaceID ids2[3] = {
			SL_IID_BUFFERQUEUE,
			SL_IID_VOLUME,
			//SL_IID_EFFECTSEND,
			//SL_IID_MUTESOLO,
	};
	const SLboolean req2[3] = {
			SL_BOOLEAN_TRUE,
			SL_BOOLEAN_TRUE,
			//SL_BOOLEAN_TRUE,
			//SL_BOOLEAN_TRUE,
	};

	result = (*handle->engineEngine)->CreateAudioPlayer(handle->engineEngine,
	                                                    &handle->bqPlayerObject, &audioSrc,
	                                                    &audioSnk, 2, ids2, req2);
	if (result != SL_RESULT_SUCCESS) {
		WAVE_OUT_LOGD("waveOutOpen() engineEngine->CreateAudioPlayer error: %d", result);
		waveOutClose(handle);
		return MMSYSERR_ERROR;
	}

	// realize the player
	result = (*handle->bqPlayerObject)->Realize(handle->bqPlayerObject, SL_BOOLEAN_FALSE);
	if (result != SL_RESULT_SUCCESS) {
		WAVE_OUT_LOGD("waveOutOpen() bqPlayerObject->Realize error: %d", result);
		waveOutClose(handle);
		return MMSYSERR_ERROR;
	}

	// get the play interface
	result = (*handle->bqPlayerObject)->GetInterface(handle->bqPlayerObject, SL_IID_PLAY,
	                                                 &handle->bqPlayerPlay);
	if (result != SL_RESULT_SUCCESS) {
		WAVE_OUT_LOGD("waveOutOpen() bqPlayerObject->GetInterface SL_IID_PLAY error: %d", result);
		waveOutClose(handle);
		return MMSYSERR_ERROR;
	}

	// get the buffer queue interface
	result = (*handle->bqPlayerObject)->GetInterface(handle->bqPlayerObject, SL_IID_BUFFERQUEUE,
	                                                 &handle->bqPlayerBufferQueue);
	if (result != SL_RESULT_SUCCESS) {
		WAVE_OUT_LOGD("waveOutOpen() bqPlayerObject->GetInterface SL_IID_BUFFERQUEUE error: %d",
		              result);
		waveOutClose(handle);
		return MMSYSERR_ERROR;
	}

	// register callback on the buffer queue
	result = (*handle->bqPlayerBufferQueue)->RegisterCallback(handle->bqPlayerBufferQueue,
	                                                          bqPlayerCallback, handle);
	if (result != SL_RESULT_SUCCESS) {
		WAVE_OUT_LOGD("waveOutOpen() bqPlayerBufferQueue->RegisterCallback error: %d", result);
		waveOutClose(handle);
		return MMSYSERR_ERROR;
	}

	// get the volume interface
	result = (*handle->bqPlayerObject)->GetInterface(handle->bqPlayerObject, SL_IID_VOLUME,
	                                                 &handle->bqPlayerVolume);
	if (result != SL_RESULT_SUCCESS) {
		WAVE_OUT_LOGD("waveOutOpen() bqPlayerObject->GetInterface SL_IID_VOLUME error: %d", result);
		waveOutClose(handle);
		return MMSYSERR_ERROR;
	}

	// set the player's state to playing
	result = (*handle->bqPlayerPlay)->SetPlayState(handle->bqPlayerPlay, SL_PLAYSTATE_PLAYING);
	if (result != SL_RESULT_SUCCESS) {
		WAVE_OUT_LOGD("waveOutOpen() bqPlayerObject->SetPlayState error: %d", result);
		waveOutClose(handle);
		return MMSYSERR_ERROR;
	}

#if defined NEW_WIN32_SOUND_ENGINE
	sem_init(&handle->waveOutLock, 0, 20);
#else
	struct sigevent sev;
	sev.sigev_notify = SIGEV_THREAD;
	sev.sigev_notify_function = (void (*)(
			sigval_t)) onPlayerDoneTimerCallback; //this function will be called when timer expires
	sev.sigev_value.sival_ptr = handle; //this argument will be passed to cbf
	sev.sigev_notify_attributes = NULL;
	timer_t *timer = &(handle->playerDoneTimer);
	if (timer_create(CLOCK_MONOTONIC, &sev, timer) == -1) {
		WAVE_OUT_LOGD("waveOutOpen() ERROR in timer_create");
		handle->playerDoneTimer = 0;
		waveOutClose(handle);
		return MMSYSERR_ERROR;
	}

	long delayInMilliseconds = 1000; // msecs
	handle->playerDoneTimerSetTimes.it_value.tv_sec = delayInMilliseconds / 1000;
	handle->playerDoneTimerSetTimes.it_value.tv_nsec = (delayInMilliseconds % 1000) * 1000000;
	handle->playerDoneTimerSetTimes.it_interval.tv_sec = 0;
	handle->playerDoneTimerSetTimes.it_interval.tv_nsec = 0;
#endif

	*phwo = handle;
	return MMSYSERR_NOERROR;
}

MMRESULT waveOutReset(HWAVEOUT hwo) {
	WAVE_OUT_LOGD("waveOutReset()");
	//TODO
	return 0;
}

MMRESULT waveOutClose(HWAVEOUT handle) {
	WAVE_OUT_LOGD("waveOutClose()");

	// destroy buffer queue audio player object, and invalidate all associated interfaces
	if (handle->bqPlayerObject != NULL) {
		(*handle->bqPlayerObject)->Destroy(handle->bqPlayerObject);
		handle->bqPlayerObject = NULL;
		handle->bqPlayerPlay = NULL;
		handle->bqPlayerBufferQueue = NULL;
		handle->bqPlayerVolume = NULL;
	}

	// destroy output mix object, and invalidate all associated interfaces
	if (handle->outputMixObject != NULL) {
		(*handle->outputMixObject)->Destroy(handle->outputMixObject);
		handle->outputMixObject = NULL;
	}

	// destroy engine object, and invalidate all associated interfaces
	if (handle->engineObject != NULL) {
		(*handle->engineObject)->Destroy(handle->engineObject);
		handle->engineObject = NULL;
		handle->engineEngine = NULL;
	}

	pthread_mutex_destroy(&handle->audioEngineLock);

#if defined NEW_WIN32_SOUND_ENGINE
	sem_destroy(&handle->waveOutLock);
#else
	onPlayerDone(handle);
	if (handle->playerDoneTimer)
		timer_delete(handle->playerDoneTimer);
#endif

	memset(handle, 0, sizeof(struct _HWAVEOUT));
	free(handle);
	return 0;
}

MMRESULT waveOutPrepareHeader(HWAVEOUT hwo, LPWAVEHDR pwh, UINT cbwh) {
	WAVE_OUT_LOGD("waveOutPrepareHeader()");
	//TODO
	return 0;
}

MMRESULT waveOutUnprepareHeader(HWAVEOUT hwo, LPWAVEHDR pwh, UINT cbwh) {
	WAVE_OUT_LOGD("waveOutUnprepareHeader()");
	//TODO
	return 0;
}

MMRESULT waveOutWrite(HWAVEOUT hwo, LPWAVEHDR pwh, UINT cbwh) {
	WAVE_OUT_LOGD("waveOutWrite()");

#if defined NEW_WIN32_SOUND_ENGINE

	WAVE_OUT_LOGD("waveOutWrite() before sem_wait() -1");
	sem_wait(&hwo->waveOutLock); // Decrement, lock if 0
	WAVE_OUT_LOGD("waveOutWrite() after sem_wait() -1");


	LPWAVEHDR pWaveHeaderNextToWriteBackup = hwo->pWaveHeaderNextToWrite;

	pthread_mutex_lock(&hwo->audioEngineLock);
	if(hwo->pWaveHeaderNextToWrite) {
		hwo->pWaveHeaderNextToWrite->lpNext = pwh;
	} else {
		hwo->pWaveHeaderNextToRead = pwh;
	}
	hwo->pWaveHeaderNextToWrite = pwh;
	pwh->lpNext = NULL;
	pthread_mutex_unlock(&hwo->audioEngineLock);

	WAVE_OUT_LOGD("waveOutWrite() bqPlayerBufferQueue->Enqueue() play right now");
	SLresult result = (*hwo->bqPlayerBufferQueue)->Enqueue(hwo->bqPlayerBufferQueue, pwh->lpData, pwh->dwBufferLength);
	if (SL_RESULT_SUCCESS != result) {
		WAVE_OUT_LOGD("waveOutWrite() bqPlayerBufferQueue->Enqueue() error: %d (SL_RESULT_BUFFER_INSUFFICIENT=7)", result);

		pthread_mutex_lock(&hwo->audioEngineLock);
		if(pWaveHeaderNextToWriteBackup) {
			hwo->pWaveHeaderNextToWrite = pWaveHeaderNextToWriteBackup;
			hwo->pWaveHeaderNextToWrite->lpNext = NULL;
			if(hwo->pWaveHeaderNextToRead == pwh) {
				hwo->pWaveHeaderNextToRead = pWaveHeaderNextToWriteBackup;
			}
		} else {
			hwo->pWaveHeaderNextToWrite = NULL;
			hwo->pWaveHeaderNextToRead = NULL;
		}
		pthread_mutex_unlock(&hwo->audioEngineLock);

		PostThreadMessage(hwo->dwCallback, MM_WOM_DONE, hwo, pwh);

		sem_post(&hwo->waveOutLock);

		return MMSYSERR_ERROR;
	}

#else

	pwh->lpNext = NULL;
	pthread_mutex_lock(&hwo->audioEngineLock);
	if (hwo->pWaveHeaderNext == NULL) {
		hwo->pWaveHeaderNext = pwh;
		WAVE_OUT_LOGD("waveOutWrite() bqPlayerBufferQueue->Enqueue() play right now");
		SLresult result = (*hwo->bqPlayerBufferQueue)->Enqueue(hwo->bqPlayerBufferQueue,
		                                                       pwh->lpData, pwh->dwBufferLength);
		if (SL_RESULT_SUCCESS != result) {
			WAVE_OUT_LOGD(
					"waveOutWrite() bqPlayerBufferQueue->Enqueue() error: %d (SL_RESULT_BUFFER_INSUFFICIENT=7)",
					result);
			hwo->pWaveHeaderNext = NULL;	// not queued: the next one starts anew
			free(pwh->lpData);
			free(pwh);
			pthread_mutex_unlock(&hwo->audioEngineLock);
			return MMSYSERR_ERROR;
		}
	} else {
		LPWAVEHDR pWaveHeaderNext = hwo->pWaveHeaderNext;
		while (pWaveHeaderNext->lpNext)
			pWaveHeaderNext = pWaveHeaderNext->lpNext;
		WAVE_OUT_LOGD("waveOutWrite() play when finishing the current one");
		pWaveHeaderNext->lpNext = pwh;
	}
	pthread_mutex_unlock(&hwo->audioEngineLock);

	if (timer_settime(hwo->playerDoneTimer, 0, &(hwo->playerDoneTimerSetTimes), NULL) == -1) {
		WAVE_OUT_LOGD("waveOutWrite() ERROR in timer_settime (playerDoneTimerSetTimes)");
	}

#endif

	return MMSYSERR_NOERROR;
}


MMRESULT waveOutGetDevCaps(UINT_PTR uDeviceID, LPWAVEOUTCAPS pwoc, UINT cbwoc) {
	WAVE_OUT_LOGD("waveOutGetDevCaps()");
	if (pwoc) {
		pwoc->dwFormats = WAVE_FORMAT_4M08;
	}
	return MMSYSERR_NOERROR;
}

MMRESULT waveOutGetID(HWAVEOUT hwo, LPUINT puDeviceID) {
	WAVE_OUT_LOGD("waveOutGetID()");
	//TODO
	return 0;
}


HWND CreateWindow() {
	HANDLE handle = malloc(sizeof(struct _HANDLE));
	memset(handle, 0, sizeof(struct _HANDLE));
	handle->handleType = HANDLE_TYPE_WINDOW;
	handle->windowDC = CreateCompatibleDC(NULL);
	return handle;
}

#if COMMON_ANDROID_DIALOGS
extern BOOL AndroidDialogDestroy(HWND);
#endif
BOOL DestroyWindow(HWND hWnd) {
	if (hWnd == NULL) return TRUE;		// stop() before the calculator's window was made (activity closed at once)
#if COMMON_ANDROID_DIALOGS
	if (AndroidDialogDestroy(hWnd)) return TRUE;
#endif
	memset(hWnd, 0, sizeof(struct _HANDLE));
	free(hWnd);
	return TRUE;
}

BOOL GetWindowPlacement(HWND hWnd, WINDOWPLACEMENT *lpwndpl) {
	if (lpwndpl) {
		lpwndpl->rcNormalPosition.left = 0;
		lpwndpl->rcNormalPosition.top = 0;
	}
	return TRUE;
}

BOOL SetWindowPlacement(HWND hWnd, CONST WINDOWPLACEMENT *lpwndpl) { return 0; }

extern void draw();

BOOL InvalidateRect(HWND hWnd, CONST RECT *lpRect, BOOL bErase) {
	// Update when switch the screen off
	draw(); //TODO Need a true WM_PAINT event!
	return 0;
}

BOOL AdjustWindowRect(LPRECT lpRect, DWORD dwStyle, BOOL bMenu) { return 0; }

LONG GetWindowLong(HWND hWnd, int nIndex) { return 0; }

HMENU GetMenu(HWND hWnd) { return NULL; }

int GetMenuItemCount(HMENU hMenu) { return 0; }

UINT GetMenuItemID(HMENU hMenu, int nPos) { return 0; }

HMENU GetSubMenu(HMENU hMenu, int nPos) { return NULL; }

int GetMenuString(HMENU hMenu, UINT uIDItem, LPTSTR lpString, int cchMax, UINT flags) { return 0; }

BOOL DeleteMenu(HMENU hMenu, UINT uPosition, UINT uFlags) { return FALSE; }

BOOL InsertMenu(HMENU hMenu, UINT uPosition, UINT uFlags, UINT_PTR uIDNewItem,
                LPCTSTR lpNewItem) { return FALSE; }

BOOL SetWindowPos(HWND hWnd, HWND hWndInsertAfter, int X, int Y, int cx, int cy,
                  UINT uFlags) { return 0; }

BOOL WINAPI SetWindowOrgEx(HDC hdc, int x, int y, LPPOINT lppt) {
	if (lppt) {
		lppt->x = hdc->windowOriginX;
		lppt->y = hdc->windowOriginY;
	}
	hdc->windowOriginX = x;
	hdc->windowOriginY = y;
	return TRUE;
}

// GDI
HGDIOBJ SelectObject(HDC hdc, HGDIOBJ h) {
	if (h) {
		switch (h->handleType) {
			case HGDIOBJ_TYPE_PEN:
				break;
			case HGDIOBJ_TYPE_BRUSH: {
				HBRUSH oldSelectedBrushColor = hdc->selectedBrushColor;
				hdc->selectedBrushColor = h;
				return oldSelectedBrushColor;
			}
			case HGDIOBJ_TYPE_FONT:
				break;
			case HGDIOBJ_TYPE_BITMAP: {
#if COMMON_FACE_NATIVE_BGRX
				if (h->nativeBgrx) {
					// Windows face DIBs store BGRX, Android canvases consume RGBA.
					UINT *pixels = (UINT *)h->bitmapBits;
					size_t count = (size_t)h->bitmapInfoHeader->biWidth * abs(h->bitmapInfoHeader->biHeight);
					for (size_t i = 0; i < count; ++i) {
						UINT rgb = pixels[i];
						pixels[i] = 0xff000000 | ((rgb & 255) << 16) | (rgb & 0xff00) | ((rgb >> 16) & 255);
					}
					h->nativeBgrx = FALSE;
				}
#endif
				HBITMAP oldSelectedBitmap = hdc->selectedBitmap;
				hdc->selectedBitmap = h;
				return oldSelectedBitmap;
			}
			case HGDIOBJ_TYPE_REGION:
				break;
			case HGDIOBJ_TYPE_PALETTE: {
				HPALETTE oldSelectedPalette = hdc->selectedPalette;
				hdc->selectedPalette = h;
				return oldSelectedPalette;
			}
			default:
				break;
		}
	}
	return NULL;
}

int GetObject(HGDIOBJ h, int c, LPVOID pv) {
	if (h) {
		switch (h->handleType) {
			case HGDIOBJ_TYPE_PEN:
				break;
			case HGDIOBJ_TYPE_BRUSH:
				break;
			case HGDIOBJ_TYPE_FONT:
				break;
			case HGDIOBJ_TYPE_BITMAP:
				if (h && c == sizeof(BITMAP) && pv) {
					BITMAP *pBITMAP = (BITMAP *) pv;
					HBITMAP hBITMAP = (HBITMAP) h;
					pBITMAP->bmType = 0;
					pBITMAP->bmWidth = hBITMAP->bitmapInfoHeader->biWidth;
					pBITMAP->bmHeight = abs(hBITMAP->bitmapInfoHeader->biHeight);
					pBITMAP->bmWidthBytes = (4 * ((hBITMAP->bitmapInfoHeader->biWidth *
					                               hBITMAP->bitmapInfoHeader->biBitCount + 31) /
					                              32));
					pBITMAP->bmPlanes = hBITMAP->bitmapInfoHeader->biPlanes;
					pBITMAP->bmBitsPixel = hBITMAP->bitmapInfoHeader->biBitCount;
					pBITMAP->bmBits = (LPVOID) hBITMAP->bitmapBits;
					return sizeof(BITMAP);
				}
				break;
			case HGDIOBJ_TYPE_REGION:
				break;
			case HGDIOBJ_TYPE_PALETTE:
				break;
			default:
				break;
		}
	}
	return 0;
}

HGDIOBJ GetCurrentObject(HDC hdc, UINT type) {
	if (hdc)
		return hdc->selectedBitmap;
	return NULL;
}

BOOL DeleteObject(HGDIOBJ ho) {
	PAINT_LOGD("PAINT DeleteObject(ho: %p)", ho);
	if (ho) {
		switch (ho->handleType) {
			case HGDIOBJ_TYPE_PALETTE: {
				PAINT_LOGD("PAINT DeleteObject() HGDIOBJ_TYPE_PALETTE");
				ho->handleType = HGDIOBJ_TYPE_INVALID;
				if (ho->paletteLog)
					free(ho->paletteLog);
				ho->paletteLog = NULL;
				free(ho);
				return TRUE;
			}
			case HGDIOBJ_TYPE_BITMAP: {
				PAINT_LOGD("PAINT DeleteObject() HGDIOBJ_TYPE_BITMAP");
				if (ho == rootBITMAP)
					return FALSE;
				ho->handleType = HGDIOBJ_TYPE_INVALID;
				if (ho->bitmapInfo)
					free((void *) ho->bitmapInfo);
				ho->bitmapInfo = NULL;
				ho->bitmapInfoHeader = NULL;
				if (ho->bitmapBits)
					free((void *) ho->bitmapBits);
				ho->bitmapBits = NULL;
				free(ho);
				return TRUE;
			}
			case HGDIOBJ_TYPE_BRUSH: {
				PAINT_LOGD("PAINT DeleteObject() HGDIOBJ_TYPE_BRUSH");
				ho->handleType = HGDIOBJ_TYPE_INVALID;
				ho->brushColor = 0;
				free(ho);
				return TRUE;
			}
			default:
				break;
		}
	}
	return FALSE;
}

HGDIOBJ GetStockObject(int i) {
	//TODO
	return NULL;
}

HPALETTE CreatePalette(CONST LOGPALETTE *plpal) {
	HGDIOBJ handle = (HGDIOBJ) malloc(sizeof(_HGDIOBJ));
	memset(handle, 0, sizeof(_HGDIOBJ));
	handle->handleType = HGDIOBJ_TYPE_PALETTE;
	if (plpal && plpal->palNumEntries >= 0 && plpal->palNumEntries <= 256) {
		size_t structSize =
				sizeof(LOGPALETTE) + sizeof(PALETTEENTRY) * (size_t) (plpal->palNumEntries - 1);
		handle->paletteLog = malloc(structSize);
		memcpy(handle->paletteLog, plpal, structSize);
	}
	return handle;
}

HPALETTE SelectPalette(HDC hdc, HPALETTE hPal, BOOL bForceBkgd) {
	if (!hdc)
		return NULL;
	HPALETTE hOldPal = hdc->selectedPalette;
	hdc->selectedPalette = hPal;
	return hOldPal;
}

UINT RealizePalette(HDC hdc) {
	if (hdc && hdc->selectedPalette) {
		PLOGPALETTE paletteLog = hdc->selectedPalette->paletteLog;
		if (paletteLog) {
			HPALETTE oldRealizedPalette = hdc->realizedPalette;
			hdc->realizedPalette = CreatePalette(paletteLog);
			if (oldRealizedPalette)
				DeleteObject(oldRealizedPalette);
		}
	}
	return 0;
}

COLORREF SetBkColor(HDC hdc, COLORREF color) {
	COLORREF backgroundColorBackup = hdc->backgroundColor;
	hdc->backgroundColor = color;
	hdc->isBackgroundColorSet = TRUE;
	return backgroundColorBackup;
}

// DC

HDC CreateCompatibleDC(HDC hdc) {
	HDC handle = (HDC) malloc(sizeof(struct _HDC));
	memset(handle, 0, sizeof(struct _HDC));
	handle->handleType = HDC_TYPE_DC;
	handle->hdcCompatible = hdc;
	handle->selectedBitmap = rootBITMAP;
	return handle;
}

HDC GetDC(HWND hWnd) {
	if (!hWnd)
		return NULL;
	return hWnd->windowDC;
}

int ReleaseDC(HWND hWnd, HDC hDC) {
	if (!hWnd)
		return NULL;
	hWnd->windowDC = NULL; //?
	return TRUE;
}

BOOL DeleteDC(HDC hdc) {
	memset(hdc, 0, sizeof(struct _HDC));
	free(hdc);
	return TRUE;
}

HBRUSH  WINAPI CreateSolidBrush(COLORREF color) {
	HGDIOBJ handle = (HGDIOBJ) malloc(sizeof(_HGDIOBJ));
	memset(handle, 0, sizeof(_HGDIOBJ));
	handle->handleType = HGDIOBJ_TYPE_BRUSH;
	handle->brushColor = color;
	return handle;
}

BOOL MoveToEx(HDC hdc, int x, int y, LPPOINT lppt) {
	//TODO
	return 0;
}

BOOL LineTo(HDC hdc, int x, int y) {
	//TODO
	return 0;
}

BOOL PatBlt(HDC hdcDest, int x, int y, int w, int h, DWORD rop) {
	PAINT_LOGD("PAINT PatBlt(hdcDest: %p, x: %d, y: %d, w: %d, h: %d, rop: 0x%08x)", hdcDest, x, y,
	           w, h, rop);

	if ((hdcDest->selectedBitmap || hdcDest->hdcCompatible == NULL) && w && h) {
		HBITMAP hBitmapDestination = NULL;
		void *pixelsDestination = NULL;
		int destinationWidth = 0;
		int destinationHeight = 0;
		float destinationStride = 0;

		JNIEnv *jniEnv = NULL;
		jobject paintTarget = NULL;

		if (hdcDest->hdcCompatible == NULL) {
			// We update the main window

			jint ret;
			BOOL needDetach = FALSE;
			ret = (*java_machine)->GetEnv(java_machine, (void **) &jniEnv, JNI_VERSION_1_6);
			if (ret == JNI_EDETACHED) {
				// GetEnv: not attached
				ret = (*java_machine)->AttachCurrentThread(java_machine, &jniEnv, NULL);
				if (ret == JNI_OK) {
					needDetach = TRUE;
				}
			}

			destinationWidth = androidBitmapInfo.width;
			destinationHeight = androidBitmapInfo.height;

			destinationStride = androidBitmapInfo.stride;

//	        RECT newRectangleToUpdate;
//	        newRectangleToUpdate.left = x;
//	        newRectangleToUpdate.top = y;
//	        newRectangleToUpdate.right = x + w;
//	        newRectangleToUpdate.bottom = y + h;
//	        UnionRect(&mainViewRectangleToUpdate, &mainViewRectangleToUpdate, &newRectangleToUpdate);

			paintTarget = paintBitmap();
			if ((ret = AndroidBitmap_lockPixels(jniEnv, paintTarget, &pixelsDestination)) <
			    0) {
				LOGD("AndroidBitmap_lockPixels() failed ! error=%d", ret);
				return FALSE;
			}
		} else {
			hBitmapDestination = hdcDest->selectedBitmap;
			pixelsDestination = (void *) hBitmapDestination->bitmapBits;

			destinationWidth = hBitmapDestination->bitmapInfoHeader->biWidth;
			destinationHeight = abs(hBitmapDestination->bitmapInfoHeader->biHeight);
			//TODO destinationTopDown = hBitmapDestination->bitmapInfoHeader->biHeight < 0;

			destinationStride = (float) (4 * ((destinationWidth *
			                                   hBitmapDestination->bitmapInfoHeader->biBitCount +
			                                   31) / 32));
		}

		x -= hdcDest->windowOriginX;
		y -= hdcDest->windowOriginY;

		HPALETTE palette = hdcDest->realizedPalette;
		if (!palette)
			palette = hdcDest->selectedPalette;
		PALETTEENTRY *palPalEntry =
				palette && palette->paletteLog ?
				palette->paletteLog->palPalEntry : NULL;

		COLORREF brushColor = 0xFF000000; // 0xAABBGGRR
		if (hdcDest->selectedBrushColor) {
			brushColor = hdcDest->selectedBrushColor->brushColor;
		}

		// Clip to the destination: callers may pass rectangles that run off the bitmap.
		for (int currentY = max(0, y); currentY < min(destinationHeight, y + h); currentY++) {
			for (int currentX = max(0, x); currentX < min(destinationWidth, x + w); currentX++) {
				BYTE *destinationPixel =
						pixelsDestination + (int) (destinationStride * currentY + 4.0 * currentX);

				// -> ARGB_8888
				switch (rop) {
					case DSTINVERT:
						destinationPixel[0] = (BYTE) (255 - destinationPixel[0]);
						destinationPixel[1] = (BYTE) (255 - destinationPixel[1]);
						destinationPixel[2] = (BYTE) (255 - destinationPixel[2]);
						destinationPixel[3] = 255;
						break;
					case BLACKNESS:
						destinationPixel[0] = palPalEntry ? palPalEntry[0].peRed : 0;
						destinationPixel[1] = palPalEntry ? palPalEntry[0].peGreen : 0;
						destinationPixel[2] = palPalEntry ? palPalEntry[0].peBlue : 0;
						destinationPixel[3] = 255;
						break;
					case WHITENESS:
						destinationPixel[0] = 255; //palPalEntry[1].peRed;
						destinationPixel[1] = 255; //palPalEntry[1].peGreen;
						destinationPixel[2] = 255; //palPalEntry[1].peBlue;
						destinationPixel[3] = 255;
						break;
					case PATCOPY:
						// 0xAABBGGRR
						*((UINT *) destinationPixel) = brushColor;
						break;
					default:
						break;
				}
			}
		}

		if (jniEnv) {
			AndroidPictureDamage(x, y, x + w, y + h);
			AndroidBitmap_unlockPixels(jniEnv, paintTarget);
		}
	}
	return 0;
}

#define ROP_PSDPxax 0x00B8074A                // ternary ROP
#define ROP_PDSPxax 0x00D80745

BOOL BitBlt(HDC hdc, int x, int y, int cx, int cy, HDC hdcSrc, int x1, int y1, DWORD rop) {
#if COMMON_SCREEN_READBACK_BITBLT
	// Copy from the window (the Android screen bitmap) into a 32-bit memory DIB (Emu42+).
	if (hdcSrc && hdcSrc->hdcCompatible == NULL && hdc && hdc->hdcCompatible &&
	    rop == SRCCOPY && hdc->selectedBitmap && hdc->selectedBitmap->bitmapInfoHeader &&
	    hdc->selectedBitmap->bitmapInfoHeader->biBitCount == 32) {
		HBITMAP dst = hdc->selectedBitmap;
		JNIEnv *env = getJNIEnvironment();
		void *src = NULL;
		if (!bitmapMainScreen || !env || AndroidBitmap_lockPixels(env, bitmapMainScreen, &src) < 0) return FALSE;
		int height = dst->bitmapInfoHeader->biHeight, width = dst->bitmapInfoHeader->biWidth;
		for (int j = 0; j < cy; j++) {
			int sy = y1 + j - hdcSrc->windowOriginY, dy = height < 0 ? y + j : height - 1 - (y + j);
			if (sy < 0 || sy >= androidBitmapInfo.height || dy < 0 || dy >= abs(height)) continue;
			int sx = x1 - hdcSrc->windowOriginX, start = max(0, max(-sx, -x));
			int stop = min(cx, min((int) androidBitmapInfo.width - sx, width - x));
			if (stop > start) memcpy((DWORD *) dst->bitmapBits + dy * width + x + start,
			                         (BYTE *) src + sy * androidBitmapInfo.stride + 4 * (sx + start), 4 * (stop - start));
		}
		AndroidBitmap_unlockPixels(env, bitmapMainScreen);
		return TRUE;
	}
#endif
	if (hdcSrc && hdcSrc->selectedBitmap && hdcSrc->selectedBitmap->bitmapInfoHeader) {
		HBITMAP hBitmap = hdcSrc->selectedBitmap;
		int sourceWidth = hBitmap->bitmapInfoHeader->biWidth;
		int sourceHeight = abs(hBitmap->bitmapInfoHeader->biHeight);
		return StretchBlt(hdc, x, y, cx, cy, hdcSrc, x1, y1, min(cx, sourceWidth),
		                  min(cy, sourceHeight), rop);
	}
	return FALSE;
}

int SetStretchBltMode(HDC hdc, int mode) {
	//TODO
	return 0;
}

extern BOOL AndroidTransparentPixel(DWORD rgba);

BOOL
StretchBlt(HDC hdcDest, int xDest, int yDest, int wDest, int hDest, HDC hdcSrc, int xSrc, int ySrc,
           int wSrc, int hSrc, DWORD rop) {
	PAINT_LOGD(
			"PAINT StretchBlt(hdcDest: %p, xDest: %d, yDest: %d, wDest: %d, hDest: %d, hdcSrc: %p, xSrc: %d, ySrc: %d, wSrc: %d, hSrc: %d, rop: 0x%08x)",
			hdcDest, xDest, yDest, wDest, hDest, hdcSrc, xSrc, ySrc, wSrc, hSrc, rop);

	if (hdcDest && hdcSrc
	    && (hdcDest->selectedBitmap || hdcDest->hdcCompatible == NULL)
	    && hdcSrc->selectedBitmap && hDest && hSrc) {

		HBITMAP hBitmapSource = hdcSrc->selectedBitmap;
		void *pixelsSource = (void *) hBitmapSource->bitmapBits;

		HBITMAP hBitmapDestination = NULL;
		void *pixelsDestination = NULL;
		int destinationBitCount = 8;

		BOOL sourceTopDown = hBitmapSource->bitmapInfoHeader->biHeight < 0;
		BOOL destinationTopDown = FALSE;

		int sourceWidth = hBitmapSource->bitmapInfoHeader->biWidth;
		int sourceHeight = abs(hBitmapSource->bitmapInfoHeader->biHeight); // Can be < 0
		int destinationWidth = 0;
		int destinationHeight = 0;

		UINT sourceBitCount = hBitmapSource->bitmapInfoHeader->biBitCount;
		int sourceStride =
				4 * ((sourceWidth * hBitmapSource->bitmapInfoHeader->biBitCount + 31) / 32);
		int destinationStride = 0;

		JNIEnv *jniEnv = NULL;
		jobject paintTarget = NULL;
		jint ret;

		if (hdcDest->hdcCompatible == NULL) {
			// We update the main window

			BOOL needDetach = FALSE;
			ret = (*java_machine)->GetEnv(java_machine, (void **) &jniEnv, JNI_VERSION_1_6);
			if (ret == JNI_EDETACHED) {
				// GetEnv: not attached
				ret = (*java_machine)->AttachCurrentThread(java_machine, &jniEnv, NULL);
				if (ret == JNI_OK) {
					needDetach = TRUE;
				}
			}

			destinationWidth = androidBitmapInfo.width;
			destinationHeight = androidBitmapInfo.height;
			destinationBitCount = 32;
			destinationStride = androidBitmapInfo.stride;

			destinationTopDown = TRUE;

//	        RECT newRectangleToUpdate;
//	        newRectangleToUpdate.left = xDest;
//	        newRectangleToUpdate.top = yDest;
//	        newRectangleToUpdate.right = xDest + wDest;
//	        newRectangleToUpdate.bottom = yDest + hDest;
//	        UnionRect(&mainViewRectangleToUpdate, &mainViewRectangleToUpdate, &newRectangleToUpdate);

			paintTarget = paintBitmap();
			if ((ret = AndroidBitmap_lockPixels(jniEnv, paintTarget, &pixelsDestination)) <
			    0) {
				LOGD("AndroidBitmap_lockPixels() failed ! error=%d", ret);
				return FALSE;
			}
		} else {
			hBitmapDestination = hdcDest->selectedBitmap;
			pixelsDestination = (void *) hBitmapDestination->bitmapBits;

			destinationWidth = hBitmapDestination->bitmapInfoHeader->biWidth;
			destinationHeight = abs(hBitmapDestination->bitmapInfoHeader->biHeight);
			destinationTopDown = hBitmapDestination->bitmapInfoHeader->biHeight < 0;
			destinationBitCount = hBitmapDestination->bitmapInfoHeader->biBitCount;
			destinationStride = 4 * ((destinationWidth *
			                          hBitmapDestination->bitmapInfoHeader->biBitCount + 31) / 32);
		}

		xDest -= hdcDest->windowOriginX;
		yDest -= hdcDest->windowOriginY;

		//LOGD("StretchBlt(%p, x:%d, y:%d, w:%d, h:%d, %08x, x:%d, y:%d, w:%d, h:%d) -> sourceBitCount: %d", hdcDest->hdcCompatible, xDest, yDest, wDest, hDest, hdcSrc, xSrc, ySrc, wSrc, hSrc, sourceBitCount);

		HPALETTE palette = hdcSrc->realizedPalette;
		if (!palette)
			palette = hdcSrc->selectedPalette;
		PALETTEENTRY *palPalEntry =
				palette && palette->paletteLog ?
				palette->paletteLog->palPalEntry : NULL;
		if (!palPalEntry && sourceBitCount <= 8 && hBitmapSource->bitmapInfoHeader->biClrUsed > 0) {
			palPalEntry = (PALETTEENTRY *) hBitmapSource->bitmapInfo->bmiColors;
		}
		COLORREF brushColor = 0xFF000000; // 0xAABBGGRR
		if (hdcDest->selectedBrushColor) {
			brushColor = hdcDest->selectedBrushColor->brushColor;
		}
		COLORREF backgroundColor = 0xFF000000; // 0xAABBGGRR
		if (sourceBitCount > 1 && destinationBitCount == 1 && hdcSrc->isBackgroundColorSet) {
			backgroundColor = hdcSrc->backgroundColor;
		} else if (sourceBitCount == 1 && destinationBitCount > 1 &&
		           hdcDest->isBackgroundColorSet) {
			backgroundColor = hdcDest->backgroundColor;
		}

		StretchBltInternal(xDest, yDest, wDest, hDest,
		                   pixelsDestination, destinationBitCount, destinationStride,
		                   destinationWidth, destinationHeight,
		                   xSrc, ySrc, wSrc, hSrc,
		                   pixelsSource, sourceBitCount, sourceStride, sourceWidth, sourceHeight,
		                   rop, sourceTopDown, destinationTopDown, palPalEntry, brushColor,
		                   backgroundColor, hdcDest->clipped ? &hdcDest->clip : NULL);
        if (hdcDest->hdcCompatible == NULL && hdcSrc == hMainDC && rop == SRCCOPY
                && dwTColor != (DWORD)-1) {
            int left = max(xDest,0), right = min(xDest + wDest,destinationWidth);
            int top = max(yDest,0), bottom = min(yDest + hDest,destinationHeight);
            if (hdcDest->clipped) {
                left = max(left,hdcDest->clip.left);
                right = min(right,hdcDest->clip.right);
                top = max(top,hdcDest->clip.top);
                bottom = min(bottom,hdcDest->clip.bottom);
            }
            for (int y = top; y < bottom; ++y) {
                DWORD *row = (DWORD *)((BYTE *)pixelsDestination + y * destinationStride);
                for (int x = left; x < right; ++x)
                    if (AndroidTransparentPixel(row[x])) row[x] = 0;
            }
        }

		if (jniEnv && hdcDest->hdcCompatible == NULL) {
			AndroidPictureDamage(min(xDest, xDest + wDest), min(yDest, yDest + hDest),
			                     max(xDest, xDest + wDest), max(yDest, yDest + hDest));
		}
		if (jniEnv && hdcDest->hdcCompatible == NULL &&
		    (ret = AndroidBitmap_unlockPixels(jniEnv, paintTarget)) < 0) {
			LOGD("AndroidBitmap_unlockPixels() failed ! error=%d", ret);
			return FALSE;
		}

		return TRUE;
	}
	return FALSE;
}

// Four-bit DIBs store the left pixel in the high nibble. Always select
// the nibble by source position, including when scaling repeats a pixel.
static BYTE indexedPixel(const BYTE *row, int x, UINT depth) {
	if (depth == 8) return row[x];
	BYTE pair = row[x / 2];
	return x & 1 ? pair & 0x0F : pair >> 4;
}

void StretchBltInternal(int xDest, int yDest, int wDest, int hDest,
                        const void *pixelsDestination, int destinationBitCount,
                        int destinationStride, int destinationWidth, int destinationHeight,
                        int xSrc, int ySrc, int wSrc, int hSrc,
                        const void *pixelsSource, UINT sourceBitCount, int sourceStride,
                        int sourceWidth, int sourceHeight,
                        DWORD rop, BOOL sourceTopDown, BOOL destinationTopDown,
                        const PALETTEENTRY *palPalEntry, COLORREF brushColor,
                        COLORREF backgroundColor, const RECT *clip) {
	int dst_maxx = xDest + wDest;
	int dst_maxy = yDest + hDest;

	if (xDest < 0) {
		wDest += xDest;
		xDest = 0;
	}
	if (yDest < 0) {
		hDest += yDest;
		yDest = 0;
	}
	if (dst_maxx > destinationWidth)
		dst_maxx = destinationWidth;
	if (dst_maxy > destinationHeight)
		dst_maxy = destinationHeight;

	int src_cury, dst_cury;
	for (int y = yDest; y < dst_maxy; y++) {
		if (clip && (y < clip->top || y >= clip->bottom)) continue;
        if (sourceTopDown)
			src_cury = ySrc + (y - yDest) * hSrc / hDest; // Source top-down
		else
			src_cury = sourceHeight - 1 - (ySrc + (y - yDest) * hSrc / hDest); // Source bottom-up
		if (src_cury < 0 || src_cury >= sourceHeight)
			continue;
		if (destinationTopDown)
			dst_cury = y; // Destination top-down
		else
			dst_cury = destinationHeight - 1 - y; // Destination bottom-up

		for (int x = xDest; x < dst_maxx; x++) {
			if (clip && (x < clip->left || x >= clip->right)) continue;
            int src_curx = xSrc + (x - xDest) * wSrc / wDest;
			if (src_curx < 0 || src_curx >= sourceWidth)
				continue;

			BYTE *sourcePixelBase = pixelsSource + sourceStride * src_cury;
			BYTE *destinationPixelBase = pixelsDestination + destinationStride * dst_cury;

			COLORREF sourceColor = 0xFF000000;
			BYTE *sourceColorPointer = (BYTE *) &sourceColor;

			switch (sourceBitCount) {
				case 1: {
					//TODO https://devblogs.microsoft.com/oldnewthing/?p=29013
					// When blitting from a monochrome DC to a color DC,
					// the color black in the source turns into the destination’s text color,
					// and the color white in the source turns into the destination’s background
					// color.
					BYTE *sourcePixel = sourcePixelBase + ((UINT) src_curx >> (UINT) 3);
					UINT bitNumber = (UINT) (7 - (src_curx % 8));
					if (*sourcePixel & ((UINT) 1 << bitNumber)) {
						// Monochrome 1=White
						sourceColorPointer[0] = 255;
						sourceColorPointer[1] = 255;
						sourceColorPointer[2] = 255;
					} else {
						// Monochrome 0=Black
						sourceColorPointer[0] = 0;
						sourceColorPointer[1] = 0;
						sourceColorPointer[2] = 0;
					}
					sourceColorPointer[3] = 255;
					break;
				}
				case 4:
				case 8: {
					BYTE colorIndex = indexedPixel(sourcePixelBase, src_curx, sourceBitCount);
					if (palPalEntry) {
						sourceColorPointer[0] = palPalEntry[colorIndex].peBlue;
						sourceColorPointer[1] = palPalEntry[colorIndex].peGreen;
						sourceColorPointer[2] = palPalEntry[colorIndex].peRed;
						sourceColorPointer[3] = 255;
					} else {
						sourceColorPointer[0] = colorIndex;
						sourceColorPointer[1] = colorIndex;
						sourceColorPointer[2] = colorIndex;
						sourceColorPointer[3] = 255;
					}
					break;
				}
				case 24: {
					BYTE *sourcePixel = sourcePixelBase + 3 * src_curx;
					sourceColorPointer[0] = sourcePixel[2];
					sourceColorPointer[1] = sourcePixel[1];
					sourceColorPointer[2] = sourcePixel[0];
					sourceColorPointer[3] = 255;
					break;
				}
				case 32: {
					BYTE *sourcePixel = sourcePixelBase + 4 * src_curx;
					memcpy(sourceColorPointer, sourcePixel, 4);
					break;
				}
				default:
					break;
			}

			switch (destinationBitCount) {
				case 1: {
					//TODO https://devblogs.microsoft.com/oldnewthing/?p=29013
					// If you blit from a color DC to a monochrome DC,
					// then all pixels in the source that are equal to the background color
					// will turn white, and all other pixels will turn black.
					// In other words, GDI considers a monochrome bitmap to be
					// black pixels on a white background.
					BYTE *destinationPixel = destinationPixelBase + (x >> 3);
					UINT bitNumber = (UINT) (7 - (x % 8));
					if ((backgroundColor & 0xFFFFFF) == (sourceColor & 0xFFFFFF)) {
						*destinationPixel |= (1 << bitNumber); // 1 White
					} else {
						*destinationPixel &= ~(1 << bitNumber); // 0 Black
					}
					break;
				}
				case 4: {
					//TODO
					break;
				}
				case 8: {
					//TODO
					break;
				}
				case 24: {
					BYTE *destinationPixel = destinationPixelBase + 3 * x;
					destinationPixel[0] = sourceColorPointer[0];
					destinationPixel[1] = sourceColorPointer[1];
					destinationPixel[2] = sourceColorPointer[2];
					break;
				}
				case 32: {
					BYTE *destinationPixel = destinationPixelBase + 4 * x;
					// https://docs.microsoft.com/en-us/windows/desktop/gdi/ternary-raster-operations
					// http://www.qnx.com/developers/docs/6.4.1/gf/dev_guide/api/gf_context_set_rop.html
					if (rop == ROP_PDSPxax) { // P ^ (D & (S ^ P))
						UINT destination = *((UINT *) destinationPixel);
						*((UINT *) destinationPixel) =
								(brushColor ^ (destination & (sourceColor ^ brushColor))) |
								0xFF000000;
					} else if (rop == ROP_PSDPxax) { // P ^ (S & (D ^ P))
						UINT destination = *((UINT *) destinationPixel);
						*((UINT *) destinationPixel) =
								(brushColor ^ (sourceColor & (destination ^ brushColor))) |
								0xFF000000;
					} else if (rop == NOTSRCCOPY) { // dest = NOT source
						*((UINT *) destinationPixel) = (~sourceColor) | 0xFF000000;
					} else if (rop == SRCAND) { // dest = source AND dest
						UINT destination = *((UINT *) destinationPixel);
						*((UINT *) destinationPixel) = (sourceColor & destination) | 0xFF000000;
					} else
						*((UINT *) destinationPixel) = sourceColor;
					break;
				}
				default:
					break;
			}
		}
	}
}

UINT SetDIBColorTable(HDC hdc, UINT iStart, UINT cEntries, CONST RGBQUAD *prgbq) {
#if !COMMON_DIB_COLOR_TABLE_UPDATES_DIB
	// Update the realized logical palette only, within its bounds.
	if (prgbq
	    && hdc && hdc->realizedPalette && hdc->realizedPalette->paletteLog
	    && hdc->realizedPalette->paletteLog->palNumEntries > 0 &&
	    iStart < hdc->realizedPalette->paletteLog->palNumEntries) {
		PALETTEENTRY *palPalEntry = hdc->realizedPalette->paletteLog->palPalEntry;
		UINT nEnd = min(iStart + cEntries, (UINT) hdc->realizedPalette->paletteLog->palNumEntries);
		for (UINT i = iStart, j = 0; i < nEnd; i++, j++) {
			palPalEntry[i].peRed = prgbq[j].rgbRed;
			palPalEntry[i].peGreen = prgbq[j].rgbGreen;
			palPalEntry[i].peBlue = prgbq[j].rgbBlue;
			palPalEntry[i].peFlags = 0;
		}
	}
	return 0;
#else
	// Win32: update the color table of the DIB selected in the DC (Emu48+ LCD contrast).
    if (!hdc || !prgbq || !hdc->selectedBitmap || !hdc->selectedBitmap->bitmapInfo)
        return 0;
    BITMAPINFO *info = hdc->selectedBitmap->bitmapInfo;
    UINT count = info->bmiHeader.biClrUsed;
    if (info->bmiHeader.biBitCount > 8 || iStart >= count) return 0;
    cEntries = min(cEntries, count - iStart);
    memcpy(info->bmiColors + iStart, prgbq, cEntries * sizeof(*prgbq));

    // Photographic skins can select a logical palette as well as the LCD's DIB table.
    if (hdc->realizedPalette && hdc->realizedPalette->paletteLog) {
        LOGPALETTE *palette = hdc->realizedPalette->paletteLog;
        for (UINT i = 0; i < cEntries && iStart + i < palette->palNumEntries; ++i) {
            palette->palPalEntry[iStart+i].peRed = prgbq[i].rgbRed;
            palette->palPalEntry[iStart+i].peGreen = prgbq[i].rgbGreen;
            palette->palPalEntry[iStart+i].peBlue = prgbq[i].rgbBlue;
        }
    }
    return cEntries;
#endif
}

HBITMAP CreateBitmap(int nWidth, int nHeight, UINT nPlanes, UINT nBitCount, CONST VOID *lpBits) {
	PAINT_LOGD("PAINT CreateBitmap()");

	HGDIOBJ newHBITMAP = (HGDIOBJ) malloc(sizeof(_HGDIOBJ));
	memset(newHBITMAP, 0, sizeof(_HGDIOBJ));
	newHBITMAP->handleType = HGDIOBJ_TYPE_BITMAP;

	BITMAPINFO *newBitmapInfo = malloc(sizeof(BITMAPINFO));
	memset(newBitmapInfo, 0, sizeof(BITMAPINFO));
	newBitmapInfo->bmiHeader.biBitCount = (WORD) nBitCount;
	newBitmapInfo->bmiHeader.biClrUsed = 0;
	newBitmapInfo->bmiHeader.biWidth = nWidth;
	newBitmapInfo->bmiHeader.biHeight = nHeight;
	newBitmapInfo->bmiHeader.biPlanes = (WORD) nPlanes;
	newHBITMAP->bitmapInfo = newBitmapInfo;
	newHBITMAP->bitmapInfoHeader = (BITMAPINFOHEADER *) newBitmapInfo;

	size_t stride = (size_t) (4 * ((newBitmapInfo->bmiHeader.biWidth *
	                                newBitmapInfo->bmiHeader.biBitCount + 31) / 32));
	size_t size = abs(newBitmapInfo->bmiHeader.biHeight) * stride;
	newBitmapInfo->bmiHeader.biSizeImage = (DWORD) size;
	VOID *bitmapBits = malloc(size);
	memset(bitmapBits, 0, size);
	newHBITMAP->bitmapBits = bitmapBits;
	return newHBITMAP;
}

#include "bmp-rle.h"

// Number of RGBQUAD entries that follow a BITMAPINFOHEADER: the whole table
// of a palette DIB unless biClrUsed says fewer, and at most 256.
static UINT DibColorTableEntries(const BITMAPINFOHEADER *header) {
	if (header->biBitCount <= 8) {
		UINT full = 1u << header->biBitCount;
		return header->biClrUsed ? min(header->biClrUsed, full) : full;
	}
	return min(header->biClrUsed, 256u);
}

// A private copy of a BITMAPINFO with its color table; never shorter than
// sizeof(BITMAPINFO), so code reading bmiColors[0] stays in bounds.
static BITMAPINFO *CopyBitmapInfo(CONST BITMAPINFO *pbmi, UINT *entries) {
	UINT count = DibColorTableEntries(&pbmi->bmiHeader);
	if (pbmi->bmiHeader.biCompression == BI_BITFIELDS && count < 3) count = 3;
	size_t used = sizeof(BITMAPINFOHEADER) + count * sizeof(RGBQUAD);
	BITMAPINFO *copy = calloc(1, max(used, sizeof(BITMAPINFO)));
	if (copy) memcpy(copy, pbmi, used);
	if (entries) *entries = count;
	return copy;
}

// The app loaders pass the pixel pointer from the BMP file header. Bound
// the compressed stream by its mapped file, including when biSizeImage is
// zero. For a standalone DIB the caller must supply a compressed size.
static DWORD compressedBytes(const void *pixels, DWORD declared) {
	pthread_mutex_lock(&mappingLock);
	for (struct MappedView *view = mappedViews; view; view = view->next) {
		uintptr_t offset = (uintptr_t)pixels - (uintptr_t)view->address;
		if (offset > view->length) continue;
		size_t available = view->length - offset;
		if (!declared) declared = min(available, UINT32_MAX);
		if (declared > available) declared = 0;
		break;
	}
	pthread_mutex_unlock(&mappingLock);
	return declared;
}

HBITMAP CreateDIBitmap(HDC hdc, CONST BITMAPINFOHEADER *pbmih, DWORD flInit, CONST VOID *pjBits,
                       CONST BITMAPINFO *pbmi, UINT iUsage) {
	PAINT_LOGD("PAINT CreateDIBitmap()");

	HGDIOBJ newHBITMAP = calloc(1, sizeof(*newHBITMAP));
	if (!newHBITMAP) return NULL;
	newHBITMAP->handleType = HGDIOBJ_TYPE_BITMAP;

	// Keep the color table: palette bitmaps (RLE KML backgrounds) index into it.
	BITMAPINFO *newBitmapInfo = CopyBitmapInfo(pbmi, NULL);
	if (!newBitmapInfo) {
		free(newHBITMAP);
		return NULL;
	}
	newHBITMAP->bitmapInfo = newBitmapInfo;
	newHBITMAP->bitmapInfoHeader = (BITMAPINFOHEADER *) newBitmapInfo;

	if (flInit == CBM_INIT && pjBits) {
		VOID *bitmapBits = NULL;
		if (iUsage == DIB_RGB_COLORS) {
			switch (pbmi->bmiHeader.biCompression) {
				case BI_RLE4:
				case BI_RLE8: {
					BITMAPINFOHEADER *header = &newBitmapInfo->bmiHeader;
					BMPFILE stream = { 0, compressedBytes(pjBits, header->biSizeImage), (LPBYTE)pjBits };
					size_t size = RleBmpImageBytes(header);
					if (stream.dwFileSize && size) bitmapBits = malloc(size);
					if (!bitmapBits || DecodeRleBmp(bitmapBits, header, &stream)) {
						free(bitmapBits);
						DeleteObject(newHBITMAP);
						return NULL;
					}
					header->biCompression = BI_RGB;
					header->biSizeImage = (DWORD)size;
					break;
				}
				case BI_RGB:
				case BI_BITFIELDS: {
					// We consider the source and destination dib with the same format
					size_t stride = (size_t) (4 * ((newBitmapInfo->bmiHeader.biWidth *
					                                newBitmapInfo->bmiHeader.biBitCount + 31) /
					                               32));
					size_t size = newBitmapInfo->bmiHeader.biSizeImage ?
					              newBitmapInfo->bmiHeader.biSizeImage :
					              abs(newBitmapInfo->bmiHeader.biHeight) * stride;
					bitmapBits = malloc(size);
					memcpy(bitmapBits, pjBits, size);
					break;
				}
			}
		}
		newHBITMAP->bitmapBits = bitmapBits;
	}
	return newHBITMAP;
}

HBITMAP
CreateDIBSection(HDC hdc, CONST BITMAPINFO *pbmi, UINT usage, VOID **ppvBits, HANDLE hSection,
                 DWORD offset) {
	PAINT_LOGD("PAINT CreateDIBSection()");

	HGDIOBJ newHBITMAP = (HGDIOBJ) malloc(sizeof(_HGDIOBJ));
	memset(newHBITMAP, 0, sizeof(_HGDIOBJ));
	newHBITMAP->handleType = HGDIOBJ_TYPE_BITMAP;

	UINT tableSize = 0;
	BITMAPINFO *newBitmapInfo = CopyBitmapInfo(pbmi, &tableSize);
#if COMMON_DIB_COLOR_TABLE_UPDATES_DIB
	// The DIB owns its table, so SetDIBColorTable() can update it (Emu48+).
	newBitmapInfo->bmiHeader.biClrUsed = pbmi->bmiHeader.biBitCount <= 8 ? tableSize : 0;
#endif
	newHBITMAP->bitmapInfo = newBitmapInfo;
	newHBITMAP->bitmapInfoHeader = (BITMAPINFOHEADER *) newBitmapInfo;

	// For DIB_RGB_COLORS only
	size_t stride = (size_t) (4 * ((newBitmapInfo->bmiHeader.biWidth *
	                                newBitmapInfo->bmiHeader.biBitCount + 31) / 32));
	size_t size = newBitmapInfo->bmiHeader.biSizeImage ?
	              newBitmapInfo->bmiHeader.biSizeImage :
	              abs(newBitmapInfo->bmiHeader.biHeight) * stride;
#if COMMON_FACE_NATIVE_BGRX
	newHBITMAP->nativeBgrx = pbmi->bmiHeader.biBitCount == 32 && !pbmi->bmiHeader.biSizeImage && pbmi->bmiHeader.biHeight > 0;
#endif
	newHBITMAP->bitmapBits = malloc(size);

	memset((void *) newHBITMAP->bitmapBits, 0, size);
	*ppvBits = (void *) newHBITMAP->bitmapBits;
	return newHBITMAP;
}

HBITMAP CreateCompatibleBitmap(HDC hdc, int cx, int cy) {
	PAINT_LOGD("PAINT CreateCompatibleBitmap()");

	HGDIOBJ newHBITMAP = (HGDIOBJ) malloc(sizeof(_HGDIOBJ));
	memset(newHBITMAP, 0, sizeof(_HGDIOBJ));
	newHBITMAP->handleType = HGDIOBJ_TYPE_BITMAP;

	BITMAPINFO *newBitmapInfo = malloc(sizeof(BITMAPINFO));
	memset(newBitmapInfo, 0, sizeof(BITMAPINFO));
	newHBITMAP->bitmapInfo = newBitmapInfo;
	newHBITMAP->bitmapInfoHeader = (BITMAPINFOHEADER *) newBitmapInfo;

	newBitmapInfo->bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	newBitmapInfo->bmiHeader.biWidth = cx;
	newBitmapInfo->bmiHeader.biHeight = cy;
	newBitmapInfo->bmiHeader.biBitCount = 32;

	size_t stride = (size_t) (4 * ((newBitmapInfo->bmiHeader.biWidth *
	                                newBitmapInfo->bmiHeader.biBitCount + 31) / 32));
	size_t size = abs(newBitmapInfo->bmiHeader.biHeight) * stride;
	newBitmapInfo->bmiHeader.biSizeImage = (DWORD) size;
	newHBITMAP->bitmapBits = malloc(size);
	memset((void *) newHBITMAP->bitmapBits, 0, size);
	return newHBITMAP;
}

int GetDIBits(HDC hdc, HBITMAP bitmap, UINT start, UINT lines, LPVOID bits,
              LPBITMAPINFO info, UINT usage) {
	PAINT_LOGD("PAINT GetDIBits()");
	if (!bitmap || !info || !bitmap->bitmapInfo || !bitmap->bitmapInfoHeader) return 0;
	const BITMAPINFOHEADER *source = bitmap->bitmapInfoHeader;
	UINT height = (UINT) abs(source->biHeight);
	if (!bits) {
#if COMMON_GETDIBITS_WIN32
		info->bmiHeader = *source;
		return height;
#else
		info->bmiHeader = *source;
		return 0;
#endif
	}
	if (!bitmap->bitmapBits || start >= height) return 0;
	lines = min(lines, height - start);
	size_t stride = 4u * ((source->biWidth * source->biBitCount + 31u) / 32u);
#if COMMON_GETDIBITS_WIN32
	// Win32: copy rows in the caller's orientation and report how many were copied (Emu28+).
	if (source->biBitCount != info->bmiHeader.biBitCount) return 0;
	for (UINT i = 0; i < lines; ++i) {
		UINT row = start + i;
		if ((info->bmiHeader.biHeight < 0) != (source->biHeight < 0)) row = height - 1 - row;
		memcpy((BYTE *) bits + i * stride, (BYTE *) bitmap->bitmapBits + row * stride, stride);
	}
	return lines;
#else
	// Copy the rows as they are, within the bitmap; the result stays 0 as before.
	for (UINT y = 0; y < lines; y++) {
		size_t offset = (size_t) (start + y) * stride;
		memcpy((BYTE *) bits + offset, (const BYTE *) bitmap->bitmapBits + offset, stride);
	}
	return 0;
#endif
}

COLORREF GetPixel(HDC hdc, int x, int y) {
	HBITMAP hBitmapSource = hdc->selectedBitmap;
	void *pixelsSource = (void *) hBitmapSource->bitmapBits;

	BOOL reverseHeight = hBitmapSource->bitmapInfoHeader->biHeight < 0;

	int sourceWidth = hBitmapSource->bitmapInfoHeader->biWidth;
	int sourceHeight = abs(hBitmapSource->bitmapInfoHeader->biHeight); // Can be < 0

	int sourceBitCount = hBitmapSource->bitmapInfoHeader->biBitCount;
	int sourceStride = 4 * ((sourceWidth * hBitmapSource->bitmapInfoHeader->biBitCount + 31) / 32);

	x -= hdc->windowOriginX;
	y -= hdc->windowOriginY;

	if (!reverseHeight)
		y = sourceHeight - 1 - y;

	HPALETTE palette = hdc->realizedPalette;
	if (!palette)
		palette = hdc->selectedPalette;
	PALETTEENTRY *palPalEntry = palette && palette->paletteLog ?
	                            palette->paletteLog->palPalEntry : NULL;
	if (!palPalEntry && sourceBitCount <= 8 && hBitmapSource->bitmapInfoHeader->biClrUsed > 0) {
		palPalEntry = (PALETTEENTRY *) hBitmapSource->bitmapInfo->bmiColors;
	}
	COLORREF resultColor = CLR_INVALID; // 0xAABBGGRR

	if (x >= 0 && y >= 0 && x < sourceWidth && y < sourceHeight) {
		BYTE *sourcePixel = pixelsSource + sourceStride * y;

		// -> ARGB_8888
		switch (sourceBitCount) {
			case 1:
				//TODO
				break;
			case 4:
			case 8: {
				BYTE colorIndex = indexedPixel(sourcePixel, x, sourceBitCount);
				if (palPalEntry) {
					resultColor = 0xFF000000 | RGB(palPalEntry[colorIndex].peRed,
					                               palPalEntry[colorIndex].peGreen,
					                               palPalEntry[colorIndex].peBlue);
				} else {
					resultColor = 0xFF000000 | RGB(colorIndex, colorIndex, colorIndex);
				}
				break;
			}
			case 24:
				sourcePixel += 3 * x;
				resultColor = 0xFF000000 | RGB(sourcePixel[2], sourcePixel[1], sourcePixel[0]);
				break;
			case 32:
				sourcePixel += 4 * x;
				resultColor = 0xFF000000 | RGB(sourcePixel[2], sourcePixel[1], sourcePixel[0]);
				break;
			default:
				break;
		}
	}

	return resultColor;
}

BOOL SetRect(LPRECT lprc, int xLeft, int yTop, int xRight, int yBottom) {
	if (!lprc) return FALSE;
	lprc->left = xLeft;
	lprc->right = xRight;
	lprc->top = yTop;
	lprc->bottom = yBottom;
	return TRUE;
}

BOOL SetRectEmpty(LPRECT lprc) {
	if (lprc) {
		lprc->top = 0;
		lprc->bottom = 0;
		lprc->left = 0;
		lprc->right = 0;
		return TRUE;
	}
	return FALSE;
}

BOOL IsRectEmpty(CONST RECT *lprc) {
	if (!lprc)
		return TRUE;
	return lprc->left >= lprc->right || lprc->top >= lprc->bottom;
}

// This comes from Wine source code
BOOL UnionRect(LPRECT dest, CONST RECT *src1, CONST RECT *src2) {
	if (!dest) return FALSE;
	if (IsRectEmpty(src1)) {
		if (IsRectEmpty(src2)) {
			SetRectEmpty(dest);
			return FALSE;
		} else *dest = *src2;
	} else {
		if (IsRectEmpty(src2)) *dest = *src1;
		else {
			dest->left = min(src1->left, src2->left);
			dest->right = max(src1->right, src2->right);
			dest->top = min(src1->top, src2->top);
			dest->bottom = max(src1->bottom, src2->bottom);
		}
	}
	return TRUE;
}

int SetWindowRgn(HWND hWnd, HRGN hRgn, BOOL bRedraw) {
	//TODO
	return 0;
}

HRGN ExtCreateRegion(CONST XFORM *lpx, DWORD nCount, CONST RGNDATA *lpData) {
	//TODO
	return NULL;
}

// The Java side of the finished picture (FramePublisher.java). The view hands over four equal bitmaps once per
// size; the emulator paints one of them and publishes it (see publishPicture above), the view asks for the latest.
#ifdef __ANDROID__
static AndroidBitmapInfo gPictureInfo;

// Copies a rectangle from one picture buffer to another: the emulator thread, when it published a picture.
static void copyPictureRect(int from, int to, const PictureRect *r) {
	JNIEnv *env = NULL;
	if ((*java_machine)->GetEnv(java_machine, (void **) &env, JNI_VERSION_1_6) != JNI_OK &&
	    (*java_machine)->AttachCurrentThread(java_machine, &env, NULL) != JNI_OK) return;
	void *src = NULL, *dst = NULL;
	if (AndroidBitmap_lockPixels(env, gPictureBitmaps[from], &src) < 0) return;
	if (AndroidBitmap_lockPixels(env, gPictureBitmaps[to], &dst) >= 0) {
		size_t row = 4u * (size_t) (r->right - r->left);
		for (int y = r->top; y < r->bottom; y++)
			memcpy((char *) dst + (size_t) gPictureInfo.stride * y + 4u * (size_t) r->left,
			       (char *) src + (size_t) gPictureInfo.stride * y + 4u * (size_t) r->left, row);
		AndroidBitmap_unlockPixels(env, gPictureBitmaps[to]);
	}
	AndroidBitmap_unlockPixels(env, gPictureBitmaps[from]);
}

// The view's bitmap for a new size. A timer thread can be painting the old one, or copying one picture to another, at
// this moment: the drawing lock keeps the bitmaps and their size as they are until it is done. (Taken as it is, not
// with EnterCriticalSection(): this is no repaint.) The emulator paints this bitmap until nativeSetBuffers() has all four.
void AndroidChangeBitmap(JNIEnv *env, jobject bitmap) {
	pthread_mutex_lock(&csGDILock);
	AndroidPicturesStop();
	if (bitmapMainScreen) (*env)->DeleteGlobalRef(env, bitmapMainScreen);
	bitmapMainScreen = (*env)->NewGlobalRef(env, bitmap);
	int ret = AndroidBitmap_getInfo(env, bitmapMainScreen, &androidBitmapInfo);
	if (ret < 0) LOGE("AndroidBitmap_getInfo() failed ! error=%d", ret);
	pthread_mutex_unlock(&csGDILock);
}

static void setPictureBuffers(JNIEnv *env, jobjectArray buffers) {
	AndroidPicturesStop();
	for (int i = 0; i < PICTURE_COUNT; i++) {
		if (gPictureBitmaps[i]) (*env)->DeleteGlobalRef(env, gPictureBitmaps[i]);
		gPictureBitmaps[i] = NULL;
	}
	if (buffers == NULL || (*env)->GetArrayLength(env, buffers) != PICTURE_COUNT) return;
	for (int i = 0; i < PICTURE_COUNT; i++) {
		jobject b = (*env)->GetObjectArrayElement(env, buffers, i);
		gPictureBitmaps[i] = (*env)->NewGlobalRef(env, b);
		(*env)->DeleteLocalRef(env, b);
	}
	if (AndroidBitmap_getInfo(env, gPictureBitmaps[0], &gPictureInfo) < 0) return;
	AndroidPicturesStart((int) gPictureInfo.width, (int) gPictureInfo.height, copyPictureRect, mainViewUpdateCallback);
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_FramePublisher_nativeSetBuffers(JNIEnv *env, jclass type, jobjectArray buffers) {
	pthread_mutex_lock(&csGDILock);			// as in AndroidChangeBitmap()
	setPictureBuffers(env, buffers);
	pthread_mutex_unlock(&csGDILock);
}

// The latest finished picture: its buffer number, -1 when none was published. No drawing lock.
JNIEXPORT jint JNICALL Java_org_emulator_calculator_FramePublisher_nativeAcquire(JNIEnv *env, jclass type) {
	return AndroidPictureAcquire();
}

// The buffer the emulator paints (the tests compare it with the picture the view holds).
JNIEXPORT jint JNICALL Java_org_emulator_calculator_FramePublisher_nativeBack(JNIEnv *env, jclass type) {
	return AndroidPictureBack();
}
#endif

BOOL GdiFlush(void) {
	// COMMON_GDIFLUSH_SKIP(): Emu42+ skips the repaint while its scaled view draws.
	if (!COMMON_GDIFLUSH_SKIP()) mainViewUpdateCallback();
	return 0;
}

HDC BeginPaint(HWND hWnd, LPPAINTSTRUCT lpPaint) {
	if (lpPaint) {
		memset(lpPaint, 0, sizeof(PAINTSTRUCT));
		lpPaint->fErase = TRUE;
		lpPaint->hdc = CreateCompatibleDC(NULL); //hWnd->windowDC);
		lpPaint->rcPaint.right = (short) nBackgroundW;
		lpPaint->rcPaint.bottom = (short) nBackgroundH;
		return lpPaint->hdc;
	}
	return NULL;
}

BOOL EndPaint(HWND hWnd, CONST PAINTSTRUCT *lpPaint) {
	//mainViewUpdateCallback(); //TODO May be not needed
	DeleteDC(lpPaint->hdc);
	return 0;
}

// Window

BOOL WINAPI MessageBeep(UINT uType) {
	// not heard on Android: the caller tells the user, see pasteStack()
	++beepsAndMessages[0];
	return 1;
}

BOOL WINAPI OpenClipboard(HWND hWndNewOwner) {
	return TRUE;
}

__thread void (*AndroidClipboardClosed)(void);

BOOL WINAPI CloseClipboard(VOID) {
	if (AndroidClipboardClosed) AndroidClipboardClosed();
	return 0;
}

BOOL WINAPI EmptyClipboard(VOID) {
	return TRUE;
}

HANDLE WINAPI SetClipboardData(UINT uFormat, HANDLE hMem) {
	if (uFormat == CF_TEXT) {
		clipboardCopyText((const TCHAR *) hMem);
	}
	GlobalFree(hMem);
	return NULL;
}

BOOL WINAPI IsClipboardFormatAvailable(UINT format) {
	return AndroidClipboardData(format) != NULL;
}

HANDLE WINAPI GetClipboardData(UINT uFormat) {
	return AndroidClipboardData(uFormat);
}

struct timerEvent {
	int timerId;
	UINT uDelay;
	UINT uResolution;
	LPTIMECALLBACK fptc;
	DWORD_PTR dwUser;
	UINT fuEvent;

	ULONGLONG triggerTime;

	struct timerEvent *next;
	struct timerEvent *prev;
};
static struct timerEvent timersList;
static int lastTimerId;
static pthread_mutex_t timerEventsLock;
static pthread_t timerThreadId;
static BOOL timerThreadToEnd;

static void initTimer() {
	timersList.next = &timersList;
	timersList.prev = &timersList;
	timerThreadId = 0;
	timerThreadToEnd = TRUE;
	lastTimerId = 0;
}

static void dumpTimers() {
	TIMER_LOGD("dumpTimers()");
	for (struct timerEvent *nextTimer = timersList.next;
	     nextTimer != &timersList; nextTimer = nextTimer->next) {
		TIMER_LOGD("\ttimerId: %d (%x), uDelay: %d, dwUser: %d, fuEvent: %d, triggerTime: %ld)",
		           nextTimer->timerId, nextTimer, nextTimer->uDelay, nextTimer->dwUser,
		           nextTimer->fuEvent, nextTimer->triggerTime);
	}
}

MMRESULT timeKillEvent(UINT uTimerID) {
	TIMER_LOGD("timeKillEvent(uTimerID: [%d])", uTimerID);

	pthread_mutex_lock(&timerEventsLock);

	struct timerEvent *nextTimer, *timerToFree = NULL;
	// Search the timer by id
	for (nextTimer = timersList.next; nextTimer != &timersList; nextTimer = nextTimer->next) {
		if (uTimerID == nextTimer->timerId) {
			// Remove the timer
			nextTimer->next->prev = nextTimer->prev;
			nextTimer->prev->next = nextTimer->next;
			timerToFree = nextTimer;
			break;
		}
	}
#if defined(TIMER_LOGD)
	dumpTimers();
#endif
	if (timersList.next == &timersList) {
		// The list is empty
		// Leave the thread?
		timerThreadToEnd = TRUE;
		TIMER_LOGD("timeKillEvent(uTimerID: [%d]) timerThreadToEnd = TRUE ", uTimerID);
	}
	pthread_mutex_unlock(&timerEventsLock);

	if (timerToFree)
		free(timerToFree);

	return 0; //No error
}

static void insertTimer(struct timerEvent *newTimer) {
	struct timerEvent *nextTimer;
	// Search where to insert this new timer
	for (nextTimer = timersList.next; nextTimer != &timersList; nextTimer = nextTimer->next) {
		if (newTimer->triggerTime < nextTimer->triggerTime)
			break;
	}
	// Insert this new timer
	newTimer->next = nextTimer;
	newTimer->prev = nextTimer->prev;
	nextTimer->prev->next = newTimer;
	nextTimer->prev = newTimer;

#if defined(TIMER_LOGD)
	dumpTimers();
#endif
}

static void *timerThreadStart(void *lpThreadParameter) {
	TIMER_LOGD("timerThreadStart() START");
	pthread_mutex_lock(&timerEventsLock);
	while (!timerThreadToEnd) {
		TIMER_LOGD("timerThreadStart() %ld", GetTickCount64());

		int sleep_time;
		for (;;) {
			struct timerEvent *timer = (timersList.next == &timersList ? NULL : timersList.next);
			if (!timer) {
				sleep_time = -1;
				break;
			}

			sleep_time = timer->triggerTime - GetTickCount64();
			if (sleep_time > 0)
				break;

			// Remove this timer from the linked list
			timer->next->prev = timer->prev;
			timer->prev->next = timer->next;

			struct timerEvent *timerToFree;
			if (timer->fuEvent == TIME_PERIODIC) {
				timer->triggerTime += timer->uDelay;
				/* Re-insert the timer */
				insertTimer(timer);
				timerToFree = NULL;
			} else
				timerToFree = timer;

			// Copy the timer data because we unlock the mutex!
			int timerId = timer->timerId;
			LPTIMECALLBACK fptc = timer->fptc;
			DWORD_PTR dwUser = timer->dwUser;
			UINT period = (timer->fuEvent == TIME_PERIODIC ? timer->uDelay : 0);
			ULONGLONG started = GetTickCount64();

			pthread_mutex_unlock(&timerEventsLock);

			// Call the timer callback now!
			fptc((UINT) timerId, 0, (DWORD) dwUser, 0, 0);

			pthread_mutex_lock(&timerEventsLock);
			if (timerToFree)
				free(timerToFree);

			// All timers share this thread. A periodic call that takes about its period or longer (the display on
			// a busy phone) would always be overdue, stand first in the list, and leave no turn to the others.
			// Its next call comes one period after its end; those it missed are dropped. Only the display has a
			// period this short. Timer 1 of the HP-48 and HP-42S (62 ms) counts its calls: they are always made up.
			if (period && period <= 20 && (GetTickCount64() - started) * 2 >= period) {
				// The call may have ended its own timer: look it up again.
				for (timer = timersList.next; timer != &timersList; timer = timer->next)
					if (timer->timerId == timerId) break;
				if (timer != &timersList) {
					timer->next->prev = timer->prev;
					timer->prev->next = timer->next;
					timer->triggerTime = GetTickCount64() + period;
					insertTimer(timer);
				}
			}
		}

#if defined(TIMER_LOGD)
		dumpTimers();
#endif

		if (sleep_time < 0)
			break;
		if (sleep_time == 0)
			continue;

		pthread_mutex_unlock(&timerEventsLock);
		Sleep(sleep_time > 100 ? 100 : sleep_time);
		pthread_mutex_lock(&timerEventsLock);
	}
	timerThreadId = 0;
	pthread_mutex_unlock(&timerEventsLock);
	jniDetachCurrentThread();
	TIMER_LOGD("timerThreadStart() END");
	return NULL;
}

MMRESULT
timeSetEvent(UINT uDelay, UINT uResolution, LPTIMECALLBACK fptc, DWORD_PTR dwUser, UINT fuEvent) {
	TIMER_LOGD("timeSetEvent(uDelay: %d, fuEvent: %d)", uDelay, fuEvent);

	struct timerEvent *newTimer = (struct timerEvent *) malloc(sizeof(struct timerEvent));
	if (!newTimer) return 0;

	pthread_mutex_lock(&timerEventsLock);

	newTimer->timerId = ++lastTimerId;
	newTimer->uDelay = uDelay; // In ms
	newTimer->uResolution = uResolution;
	newTimer->fptc = fptc;
	newTimer->dwUser = dwUser;
	newTimer->fuEvent = fuEvent; // TIME_ONESHOT / TIME_PERIODIC

	newTimer->triggerTime = GetTickCount64() + (ULONGLONG) uDelay;

	insertTimer(newTimer);

	timerThreadToEnd = FALSE;

	if (!timerThreadId) {
		// If not yet created, create the thread which will handle all the timers
		TIMER_LOGD("timeSetEvent() pthread_create");
		if (pthread_create(&timerThreadId, NULL, timerThreadStart, NULL) != 0) {
			TIMER_LOGD(
					"timeSetEvent() ERROR in pthread_create, errno: %d (EAGAIN 11 / EINVAL 22 / EPERM 1)",
					errno);
			//        EAGAIN Insufficient resources to create another thread.
			//        EINVAL Invalid settings in attr.
			//        ENOMEM No permission to set the scheduling policy and parameters specified in attr.
			// Unlink the timer that has no thread to run it.
			newTimer->next->prev = newTimer->prev;
			newTimer->prev->next = newTimer->next;
			free(newTimer);
			timerThreadId = 0;
			pthread_mutex_unlock(&timerEventsLock);
			return 0;
		}
		// No caller joins this worker. Detach under the list lock, before
		// the worker can exit and clear timerThreadId.
		pthread_detach(timerThreadId);
	}

	// A zero-delay one-shot may be freed immediately after unlocking.
	const MMRESULT timerId = (MMRESULT) newTimer->timerId;
	TIMER_LOGD("timeSetEvent() -> timerId: [%d]", timerId);
	pthread_mutex_unlock(&timerEventsLock);
	return timerId;
}

MMRESULT timeGetDevCaps(LPTIMECAPS ptc, UINT cbtc) {
	if (ptc) {
		ptc->wPeriodMin = 1; // ms
		ptc->wPeriodMax = 1000000; // ms -> 1000s
	}
	return 0; //No error
}

MMRESULT timeBeginPeriod(UINT uPeriod) {
	//TODO
	return 0; //No error
}

MMRESULT timeEndPeriod(UINT uPeriod) {
	//TODO
	return 0; //No error
}

VOID GetLocalTime(LPSYSTEMTIME lpSystemTime) {
	if (lpSystemTime) {
		struct timespec ts = {0, 0};
		struct tm tm = {};
		clock_gettime(CLOCK_REALTIME, &ts);
		time_t tim = ts.tv_sec;
		localtime_r(&tim, &tm);
		lpSystemTime->wYear = (WORD) (1900 + tm.tm_year);
		lpSystemTime->wMonth = (WORD) (1 + tm.tm_mon);
		lpSystemTime->wDayOfWeek = (WORD) (tm.tm_wday);
		lpSystemTime->wDay = (WORD) (tm.tm_mday);
		lpSystemTime->wHour = (WORD) (tm.tm_hour);
		lpSystemTime->wMinute = (WORD) (tm.tm_min);
		lpSystemTime->wSecond = (WORD) (tm.tm_sec);
		lpSystemTime->wMilliseconds = (WORD) (ts.tv_nsec / 1e6);
	}
}

ULONGLONG GetTickCount64(VOID) {
	struct timespec now;
	if (clock_gettime(CLOCK_MONOTONIC, &now))
		return 0;
	return (ULONGLONG) ((ULONGLONG) now.tv_sec * 1000UL + (ULONGLONG) now.tv_nsec / 1000000UL);
}

DWORD GetTickCount(VOID) {
	return (DWORD) GetTickCount64();
}

BOOL EnableWindow(HWND hWnd, BOOL bEnable) {
	//TODO
	return 0;
}

HWND GetDlgItem(HWND hDlg, int nIDDlgItem) {
	//TODO
	return NULL;
}

UINT GetDlgItemTextA(HWND hDlg, int nIDDlgItem, LPSTR lpString, int cchMax) {
	//TODO
	return 0;
}

extern TCHAR szKmlLog[10240];
extern TCHAR szKmlTitle[10240];

BOOL SetDlgItemText(HWND hDlg, int nIDDlgItem, LPCTSTR lpString) {
	if (nIDDlgItem == IDC_KMLLOG) {
		//LOGD("KML log:\r\n%s", lpString);
		// Bounded and always terminated (_tcsncpy does not terminate on overflow).
		lstrcpyn(szKmlLog, lpString, sizeof(szKmlLog) / sizeof(TCHAR));
	}
	if (nIDDlgItem == IDC_TITLE) {
		lstrcpyn(szKmlTitle, lpString, sizeof(szKmlTitle) / sizeof(TCHAR));
	}
	return 0;
}

LRESULT SendDlgItemMessage(HWND hDlg, int nIDDlgItem, UINT Msg, WPARAM wParam, LPARAM lParam) {
	//TODO
	return 0;
}

BOOL CheckDlgButton(HWND hDlg, int nIDButton, UINT uCheck) {
	//TODO
	return 0;
}

UINT IsDlgButtonChecked(HWND hDlg, int nIDButton) {
	//TODO
	return 0;
}

BOOL EndDialog(HWND hDlg, INT_PTR nResult) {
	//TODO
	if (currentDialogBoxMode == DialogBoxMode_GET_USRPRG32
	    || currentDialogBoxMode == DialogBoxMode_GET_USRPRG42
	    || currentDialogBoxMode == DialogBoxMode_SET_USRPRG32
	    || currentDialogBoxMode == DialogBoxMode_SET_USRPRG42) {
		itemDataCount = 0;
		selItemDataCount = 0;
	}
	return 0;
}

HANDLE FindFirstFileA(LPCSTR lpFileName, LPWIN32_FIND_DATAA lpFindFileData) {
	//TODO
	return INVALID_HANDLE_VALUE;
}

BOOL FindNextFileA(HANDLE hFindFile, LPWIN32_FIND_DATAA lpFindFileData) {
	//TODO
	return 0;
}

BOOL FindClose(HANDLE hFindFile) {
	//TODO
	return 0;
}

BOOL SHGetPathFromIDListA(PCIDLIST_ABSOLUTE pidl, LPSTR pszPath) {
	//TODO
	return 0;
}

HRESULT SHGetMalloc(IMalloc **ppMalloc) {
	//TODO
	return 0;
}

PIDLIST_ABSOLUTE SHBrowseForFolderA(LPBROWSEINFOA lpbi) {
	//TODO
	return NULL;
}

#ifndef IDD_USERCODE
#define IDD_USERCODE 121
#endif

INT_PTR
DialogBoxParam(HINSTANCE hInstance, LPCTSTR lpTemplateName, HWND hWndParent, DLGPROC lpDialogFunc,
               LPARAM dwInitParam) {
	if (lpTemplateName == MAKEINTRESOURCE(IDD_CHOOSEKML)) {
		// Newer cores pass the buffer for the chosen script (DialogBoxParam); older
		// ones (DialogBox, dwInitParam 0) read szCurrentKml.
		LPTSTR chosen = dwInitParam ? (LPTSTR) dwInitParam : szCurrentKml;
		if (chooseCurrentKmlMode == ChooseKmlMode_UNKNOWN) {
		} else if (chooseCurrentKmlMode == ChooseKmlMode_FILE_NEW) {
			lstrcpyn(chosen, szChosenCurrentKml, MAX_PATH);
		} else if (chooseCurrentKmlMode == ChooseKmlMode_FILE_OPEN ||
		           chooseCurrentKmlMode == ChooseKmlMode_FILE_OPEN_WITH_FOLDER) {
			// We are here because we open a state file and the embedded KML path is not reachable.
			// So, we try to find a correct KML file in the current Custom KML scripts folder.
			if (!getFirstKMLFilenameForType(Chipset.type)) {
				kmlFileNotFound = TRUE;
				return -1;
			}
			if (chosen != szCurrentKml) lstrcpyn(chosen, szCurrentKml, MAX_PATH);
		}
	} else if (lpTemplateName == MAKEINTRESOURCE(IDD_KMLLOG)) {
		lpDialogFunc(NULL, WM_INITDIALOG, 0, 0);
	} else if (lpTemplateName == MAKEINTRESOURCE(IDD_USERCODE)) {
		if (currentDialogBoxMode == DialogBoxMode_GET_USRPRG32
		    || currentDialogBoxMode == DialogBoxMode_GET_USRPRG42) {
			ResetProgramList();
			selItemDataCount = 0;
			lpDialogFunc(NULL, WM_INITDIALOG, 0, 0);    // LB_ADDSTRING collects the labels
			lpDialogFunc(NULL, WM_COMMAND, IDCANCEL, 0);
		} else if (currentDialogBoxMode == DialogBoxMode_SET_USRPRG32
		           || currentDialogBoxMode == DialogBoxMode_SET_USRPRG42) {
			ResetProgramList();
			lpDialogFunc(NULL, WM_INITDIALOG, 0, 0);
			lpDialogFunc(NULL, WM_COMMAND, IDOK, 0);
		}
	}
	return IDOK;
}

HCURSOR SetCursor(HCURSOR hCursor) {
	//TODO
	return NULL;
}

int MulDiv(int nNumber, int nNumerator, int nDenominator) {
	// Win32 MulDiv: nNumber * nNumerator / nDenominator with a signed 64-bit
	// intermediate and round-half-away-from-zero. Win32 returns -1 on a zero
	// denominator or overflow; the callers here (KML Scale, the debugger font
	// heights) use positive factors, so 0 stands in for the error cases instead.
	if (nDenominator == 0)
		return 0;
	long long product = (long long) nNumber * (long long) nNumerator;
	long long denominator = nDenominator;
	long long quotient = product / denominator;
	long long remainder = product % denominator;
	if (remainder < 0)
		remainder = -remainder;
	if (remainder * 2 >= (denominator < 0 ? -denominator : denominator))
		quotient += ((product < 0) != (denominator < 0)) ? -1 : 1;
	if (quotient < INT_MIN || quotient > INT_MAX)
		return 0;
	return (int) quotient;
}

BOOL GetKeyboardLayoutName(LPSTR pwszKLID) {
	//TODO
	//Trick to bypass UnmapROM in KillKML
	if (pbyRom == NULL && pbyRomBackup)
		pbyRom = pbyRomBackup;
	return 0;
}

void DragAcceptFiles(HWND hWnd, BOOL fAccept) {
	//TODO
}

int GetLocaleInfo(LCID Locale, LCTYPE LCType, LPSTR lpLCData, int cchData) {
	//TODO
	return 0;
}


#ifdef UNICODE


	int WINAPI wvsprintf(LPWSTR, LPCWSTR, va_list arglist) {
		return vswprintf(arg1, MAX_PATH, arg2, arglist);
	}
	DWORD GetFullPathName(LPCWSTR lpFileName, DWORD nBufferLength, LPWSTR lpBuffer, LPWSTR* lpFilePart) { return 0; }
	LPWSTR lstrcpyn(LPWSTR lpString1, LPCWSTR lpString2,int iMaxLength) {
		// Win32 semantics: copy at most iMaxLength-1 characters, always terminate,
		// and never read the source past the bound.
		if (iMaxLength > 0) {
			int i = 0;
			for (; i < iMaxLength - 1 && lpString2[i]; ++i)
				lpString1[i] = lpString2[i];
			lpString1[i] = 0;
		}
		return lpString1;
	}
	LPWSTR lstrcat(LPWSTR lpString1, LPCWSTR lpString2) {
		return NULL;
	}
	void __cdecl _wsplitpath(wchar_t const* _FullPath, wchar_t* _Drive, wchar_t* _Dir, wchar_t* _Filename, wchar_t* _Ext) {}
	int WINAPI lstrcmp(LPCWSTR lpString1, LPCWSTR lpString2) {
		return wcscmp(lpString1, lpString2);
	}
	int lstrcmpi(LPCWSTR lpString1, LPCWSTR lpString2) {
		return wcscasecmp(lpString1, lpString2);
	}
	void _wmakepath(wchar_t _Buffer, wchar_t const* _Drive, wchar_t const* _Dir, wchar_t const* _Filename, wchar_t const* _Ext)
	{
	}

#else

	int WINAPI wvsprintf(LPSTR arg1, LPCSTR arg2, va_list arglist) {
		return vsprintf(arg1, arg2, arglist);
	}
	const char pathSeparator =
#ifdef _WIN32
			'\\';
#else
			'/';
#endif

	DWORD
	GetFullPathName(LPCSTR lpFileName, DWORD nBufferLength, LPSTR lpBuffer, LPSTR *lpFilePart) {
#if COMMON_ASSET_ROOT_ALIASES
		// The bundled script folders resolve to their extracted copies (Emu42+).
		if (!strcmp(lpFileName, "assets/calculators/")) return snprintf(lpBuffer, nBufferLength, "%s/", adaptiveRoot);
		if (!strcmp(lpFileName, "assets/photofaces/")) return snprintf(lpBuffer, nBufferLength, "%s/", photoRoot);
#endif
#if COMMON_SAF_PATHS == COMMON_SAF_PATHS_MARKER
		// A SAF tree becomes a marker that CreateFile() maps back to it (Emu42+).
		if (!strncmp(lpFileName, "content://", 10)) {
			SetCurrentDirectory(lpFileName);
			return snprintf(lpBuffer, nBufferLength, "%s", COMMON_SAF_MARKER);
		}
#endif
		// Bounded: returns the size needed when lpBuffer is too small (win32-string.c).
		return (DWORD) win32_full_path(lpFileName, nBufferLength, lpBuffer, lpFilePart, pathSeparator);
	}
	LPSTR lstrcpyn(LPSTR lpString1, LPCSTR lpString2, int iMaxLength) {
		// Win32 semantics without reading past the bound: callers pass unterminated
		// text (the KML lexer), which strcpy and strlcpy would over-read.
		return win32_lstrcpyn(lpString1, lpString2, iMaxLength);
	}
	LPSTR lstrcat(LPSTR lpString1, LPCSTR lpString2) {
		return strcat(lpString1, lpString2);
	}
	void __cdecl
	_splitpath(const char *_FullPath, char *_Drive, char *_Dir, char *_Filename, char *_Ext) {
		// Win32 semantics, bounded: the directory keeps its trailing separator,
		// the file name excludes the extension, and the extension keeps its dot.
		const char *base = strrchr(_FullPath, pathSeparator);
		base = base ? base + 1 : _FullPath;
		const char *dot = strrchr(base, '.');
		if (_Drive) *_Drive = 0;
		if (_Dir) snprintf(_Dir, _MAX_DIR, "%.*s", (int) (base - _FullPath), _FullPath);
		if (_Filename) snprintf(_Filename, _MAX_FNAME, "%.*s", (int) (dot ? dot - base : strlen(base)), base);
		if (_Ext) win32_lstrcpyn(_Ext, dot ? dot : "", _MAX_EXT);
	}
	int WINAPI lstrcmp(LPCSTR lpString1, LPCSTR lpString2) {
		return strcmp(lpString1, lpString2);
	}
	int lstrcmpi(LPCSTR lpString1, LPCSTR lpString2) {
		return strcasecmp(lpString1, lpString2);
	}

	void _makepath(char _Buffer, char const *_Drive, char const *_Dir, char const *_Filename,
	               char const *_Ext) {
	}

#endif // !UNICODE


	BOOL GetClientRect(HWND hWnd, LPRECT lpRect) {
		return 0;
	}

// IO

	BOOL
	GetOverlappedResult(HANDLE hFile, LPOVERLAPPED lpOverlapped, LPDWORD lpNumberOfBytesTransferred,
	                    BOOL bWait) {
		//TODO
		return FALSE;
	}

// This is not a win32 API
	void commEvent(int commId, int eventMask) {
		SERIAL_LOGD("commEvent(commId: %d, eventMask: 0x%08x)", commId, eventMask);

		HANDLE commHandleFound = NULL;
		pthread_mutex_lock(&commsLock);
		for (int i = 0; i < MAX_CREATED_COMM; i++) {
			HANDLE commHandle = comms[i];
			if (commHandle && commHandle->commId == commId) {
				commHandleFound = commHandle;
				break;
			}
		}
		pthread_mutex_unlock(&commsLock);
		if (commHandleFound) {
			commHandleFound->commEventMask = eventMask;
			SetEvent(commHandleFound->commEvent);
		}
	}

	BOOL WaitCommEvent(HANDLE hFile, LPDWORD lpEvtMask, LPOVERLAPPED lpOverlapped) {
		SERIAL_LOGD("WaitCommEvent(hFile: %p, lpEvtMask: %p)", hFile, lpEvtMask);
		if (hFile && hFile->handleType == HANDLE_TYPE_COM) {
			SERIAL_LOGD("WaitCommEvent(hFile: %p, lpEvtMask: %p) -> WaitForSingleObject locking",
			            hFile, lpEvtMask);
			WaitForSingleObject(hFile->commEvent, INFINITE);
			SERIAL_LOGD("WaitCommEvent(hFile: %p, lpEvtMask: %p) -> WaitForSingleObject unlocked",
			            hFile, lpEvtMask);
			pthread_mutex_lock(&commsLock);
			if (lpEvtMask && hFile->commEventMask) {
				*lpEvtMask = hFile->commEventMask; //EV_RXCHAR | EV_TXEMPTY | EV_ERR
				hFile->commEventMask = 0;
			}
			pthread_mutex_unlock(&commsLock);
			SERIAL_LOGD("WaitCommEvent(hFile: %p, lpEvtMask: %p) -> *lpEvtMask=%d", hFile,
			            lpEvtMask, *lpEvtMask);
			return TRUE;
		}
		return FALSE;
	}
	BOOL ClearCommError(HANDLE hFile, LPDWORD lpErrors, LPCOMSTAT lpStat) {
		SERIAL_LOGD("ClearCommError(hFile: %p, lpErrors: %p, lpStat: %p) TODO", hFile, lpErrors,
		            lpStat);
		//TODO
		return FALSE;
	}
	BOOL SetCommTimeouts(HANDLE hFile, LPCOMMTIMEOUTS lpCommTimeouts) {
		SERIAL_LOGD("SetCommTimeouts(hFile: %p, lpCommTimeouts: %p) TODO", hFile, lpCommTimeouts);
		//TODO
		return FALSE;
	}
	BOOL SetCommMask(HANDLE hFile, DWORD dwEvtMask) {
		SERIAL_LOGD("SetCommMask(hFile: %p, dwEvtMask: 0x%08X) TODO", hFile, dwEvtMask);
		//TODO
		if (hFile && hFile->handleType == HANDLE_TYPE_COM) {
			if (dwEvtMask == 0) {
				// When 0, clear all events and force WaitCommEvent to return.
				SERIAL_LOGD("SetCommMask(hFile: %p, dwEvtMask: 0x%08X) SetEvent(hEvent: %p)", hFile,
				            dwEvtMask, hFile->commEvent);
				SetEvent(hFile->commEvent);
				return TRUE;
			}
		}
		return FALSE;
	}
	BOOL SetCommState(HANDLE hFile, LPDCB lpDCB) {
		SERIAL_LOGD("SetCommState(hFile: %p, lpDCB: %p)", hFile, lpDCB);
		if (hFile && hFile->handleType == HANDLE_TYPE_COM && lpDCB) {
			int result = setSerialPortParameters(hFile->commId,
			                                     lpDCB->BaudRate); //TODO 2 stop bits?
			if (result > 0) {
				if (hFile->commState)
					free(hFile->commState);
				hFile->commState = malloc(sizeof(struct _DCB));
				memcpy(hFile->commState, lpDCB, sizeof(struct _DCB));
			}
			return TRUE;
		}
		return FALSE;
	}
	BOOL PurgeComm(HANDLE hFile, DWORD dwFlags) {
		SERIAL_LOGD("PurgeComm(hFile: %p, dwFlags: 0x%08X) TODO", hFile, dwFlags);
		if (hFile && hFile->handleType == HANDLE_TYPE_COM)
			return serialPortPurgeComm(hFile->commId, dwFlags);
		return FALSE;
	}
	BOOL SetCommBreak(HANDLE hFile) {
		SERIAL_LOGD("SetCommBreak(hFile: %p)", hFile);
		if (hFile && hFile->handleType == HANDLE_TYPE_COM)
			return serialPortSetBreak(hFile->commId);
		return FALSE;
	}
	BOOL ClearCommBreak(HANDLE hFile) {
		SERIAL_LOGD("ClearCommBreak(hFile: %p)", hFile);
		if (hFile && hFile->handleType == HANDLE_TYPE_COM)
			return serialPortClearBreak(hFile->commId);
		return FALSE;
	}


/*
 * Winsock and socket shims live in win32-socket.c (host-portable, unit-tested);
 * declarations in win32-socket.h, included via win32-layer.h.
 */


/* DDE */

DWORD DdeQueryString(DWORD idInst, HSZ hsz, LPSTR psz, DWORD cchMax, int iCodePage) {
	//TODO
	return 0;
}

LPBYTE DdeAccessData(HDDEDATA hData, LPDWORD pcbDataSize) {
	//TODO
	return 0;
}

BOOL DdeUnaccessData(HDDEDATA hData) {
	//TODO
	return 0;
}

HDDEDATA DdeCreateDataHandle(DWORD idInst, LPBYTE pSrc, DWORD cb, DWORD cbOff, HSZ hszItem, UINT wFmt, UINT afCmd) {
	//TODO
	return 0;
}

UINT DdeInitialize(LPDWORD pidInst, PFNCALLBACK pfnCallback, DWORD afCmd, DWORD ulRes) {
	//TODO
	return 0;
}

UINT RegisterClipboardFormat(LPCSTR lpszFormat) {
	//TODO
	return 0;
}

HSZ DdeCreateStringHandle(DWORD idInst, LPCSTR psz, int iCodePage) {
	//TODO
	return 0;
}

HDDEDATA DdeNameService(DWORD idInst, HSZ hsz1, HSZ hsz2, UINT afCmd) {
	//TODO
	return 0;
}


/* The fixed Adaptive renderer stores inverse coverage in the face atlas.
   Read it directly because a monochrome GDI conversion loses edge coverage. */
void AndroidBlendFaceMask(HDC target, HDC atlas, int x, int y, int width, int height,
                          int sourceX, int sourceY, DWORD ink) {
    if (!target || !atlas || !atlas->selectedBitmap || !bitmapMainScreen) return;
    HBITMAP bitmap = atlas->selectedBitmap;
    const BITMAPINFOHEADER *header = bitmap->bitmapInfoHeader;
    if (!header || header->biBitCount != 32 || !bitmap->bitmapBits) return;
    int atlasWidth = header->biWidth, atlasHeight = abs(header->biHeight);
    x -= target->windowOriginX;
    y -= target->windowOriginY;
    int left = max(0,max(-x,-sourceX)), top = max(0,max(-y,-sourceY));
    int right = min(width,min((int)androidBitmapInfo.width - x,atlasWidth - sourceX));
    int bottom = min(height,min((int)androidBitmapInfo.height - y,atlasHeight - sourceY));
    if (left >= right || top >= bottom) return;

    JNIEnv *env;
    if ((*java_machine)->GetEnv(java_machine,(void **)&env,JNI_VERSION_1_6) != JNI_OK &&
        (*java_machine)->AttachCurrentThread(java_machine,&env,NULL) != JNI_OK) return;
    void *pixels;
    jobject paintTarget = paintBitmap();
    if (AndroidBitmap_lockPixels(env,paintTarget,&pixels) != ANDROID_BITMAP_RESULT_SUCCESS) return;
    const BYTE *source = bitmap->bitmapBits;
    for (int row = top; row < bottom; ++row) {
        int sourceRow = sourceY + row;
        if (header->biHeight > 0) sourceRow = atlasHeight - 1 - sourceRow;
        const BYTE *mask = source + 4 * ((size_t)sourceRow * atlasWidth + sourceX + left);
        BYTE *dest = (BYTE *)pixels + (size_t)(y + row) * androidBitmapInfo.stride + 4 * (x + left);
        for (int col = left; col < right; ++col, mask += 4, dest += 4) {
            unsigned coverage = 255 - mask[0];
            if (!coverage) continue;
            dest[0] = (dest[0] * (255 - coverage) + ((ink >> 16) & 255) * coverage + 127) / 255;
            dest[1] = (dest[1] * (255 - coverage) + ((ink >> 8) & 255) * coverage + 127) / 255;
            dest[2] = (dest[2] * (255 - coverage) + (ink & 255) * coverage + 127) / 255;
            dest[3] = coverage + (dest[3] * (255 - coverage) + 127) / 255;
        }
    }
    AndroidPictureDamage(x + left, y + top, x + right, y + bottom);
    AndroidBitmap_unlockPixels(env,paintTarget);
}
