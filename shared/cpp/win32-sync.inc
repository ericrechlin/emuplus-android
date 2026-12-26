// Win32 events and thread message queues. GPL-2.0-or-later.
// Included by the layer and the host debugger harness so the apps can keep
// their existing native source lists. Each supplies jniDetachCurrentThread().
#include <errno.h>
#include <time.h>

HANDLE CreateEvent(LPVOID attributes, BOOL manualReset, BOOL initiallySet, LPCTSTR name) {
	HANDLE event = calloc(1, sizeof(*event));
	if (!event) return NULL;
	if (pthread_mutex_init(&event->eventMutex, NULL) != 0) {
		free(event);
		return NULL;
	}
	if (pthread_cond_init(&event->eventCVariable, NULL) != 0) {
		pthread_mutex_destroy(&event->eventMutex);
		free(event);
		return NULL;
	}
	event->handleType = HANDLE_TYPE_EVENT;
	event->eventState = initiallySet;
	event->eventAutoReset = !manualReset;
	return event;
}

static void closeEvent(HANDLE event) {
	pthread_cond_destroy(&event->eventCVariable);
	pthread_mutex_destroy(&event->eventMutex);
	free(event);
}

BOOL SetEvent(HANDLE event) {
	if (!event) return FALSE;
	pthread_mutex_lock(&event->eventMutex);
	event->eventState = TRUE;
	if (event->eventAutoReset)
		pthread_cond_signal(&event->eventCVariable);
	else
		pthread_cond_broadcast(&event->eventCVariable);
	pthread_mutex_unlock(&event->eventMutex);
	return TRUE;
}

BOOL ResetEvent(HANDLE event) {
	if (!event) return FALSE;
	pthread_mutex_lock(&event->eventMutex);
	event->eventState = FALSE;
	pthread_mutex_unlock(&event->eventMutex);
	return TRUE;
}

// Called with the predicate's mutex held. Reuse the deadline on spurious wakes.
static DWORD waitForSignal(pthread_cond_t *condition, pthread_mutex_t *mutex,
                           const BOOL *signaled, DWORD milliseconds) {
	struct timespec deadline;
	if (!*signaled && milliseconds != INFINITE) {
		if (!milliseconds) return WAIT_TIMEOUT;
		clock_gettime(CLOCK_REALTIME, &deadline);
		deadline.tv_nsec += (milliseconds % 1000) * 1000000L;
		deadline.tv_sec += milliseconds / 1000 + deadline.tv_nsec / 1000000000L;
		deadline.tv_nsec %= 1000000000L;
	}
	while (!*signaled) {
		int error = milliseconds == INFINITE
				? pthread_cond_wait(condition, mutex)
				: pthread_cond_timedwait(condition, mutex, &deadline);
		if (error && !*signaled)
			return error == ETIMEDOUT ? WAIT_TIMEOUT : WAIT_FAILED;
	}
	return WAIT_OBJECT_0;
}

// This lock covers registration, queue operations and both owners of each
// thread handle. The worker owns it through JNI detach, the caller through
// CloseHandle. A post can never outlive the registered worker.
#define MAX_CREATED_THREAD 30
static HANDLE threads[MAX_CREATED_THREAD];
static pthread_mutex_t threadsLock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t threadExited = PTHREAD_COND_INITIALIZER;

static void destroyThread(HANDLE thread) {
	pthread_cond_destroy(&thread->messageReady);
	free(thread);
}

static void closeThread(HANDLE thread) {
	pthread_mutex_lock(&threadsLock);
	thread->threadClosed = TRUE;
	if (thread->threadFinished) destroyThread(thread);
	pthread_mutex_unlock(&threadsLock);
}

static void *ThreadStart(void *argument) {
	HANDLE thread = argument;
	thread->threadStartAddress(thread->threadParameter);
	jniDetachCurrentThread();

	pthread_mutex_lock(&threadsLock);
	threads[thread->threadIndex] = NULL;
	thread->threadFinished = TRUE;
	pthread_cond_broadcast(&threadExited);
	if (thread->threadClosed) destroyThread(thread);
	pthread_mutex_unlock(&threadsLock);
	return NULL;
}

HANDLE CreateThread(LPSECURITY_ATTRIBUTES attributes, SIZE_T stackSize,
                    LPTHREAD_START_ROUTINE start, LPVOID parameter,
                    DWORD flags, LPDWORD id) {
	HANDLE thread = calloc(1, sizeof(*thread));
	if (!thread) return NULL;
	thread->handleType = HANDLE_TYPE_THREAD;
	thread->threadStartAddress = start;
	thread->threadParameter = parameter;
	if (pthread_cond_init(&thread->messageReady, NULL) != 0) {
		free(thread);
		return NULL;
	}

	pthread_attr_t attr;
	if (pthread_attr_init(&attr) != 0) {
		destroyThread(thread);
		return NULL;
	}
	int error = pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
	// Android gives a thread less than 1 MB, and writing an HP-IL disk image takes more
	if (!stackSize) stackSize = 8 * 1024 * 1024;
	if (!error) error = pthread_attr_setstacksize(&attr, stackSize);

	pthread_mutex_lock(&threadsLock);
	int slot = 0;
	while (slot < MAX_CREATED_THREAD && threads[slot]) ++slot;
	if (slot == MAX_CREATED_THREAD) error = EAGAIN;
	if (!error) {
		thread->threadIndex = slot;
		if (id) *id = slot;
		error = pthread_create(&thread->threadId, &attr, ThreadStart, thread);
		if (!error) threads[slot] = thread;
	}
	pthread_mutex_unlock(&threadsLock);
	pthread_attr_destroy(&attr);
	if (error) {
		destroyThread(thread);
		return NULL;
	}
	return thread;
}

DWORD WaitForSingleObject(HANDLE handle, DWORD milliseconds) {
	DWORD result;
	if (handle->handleType == HANDLE_TYPE_THREAD) {
		pthread_mutex_lock(&threadsLock);
		result = waitForSignal(&threadExited, &threadsLock, &handle->threadFinished, milliseconds);
		pthread_mutex_unlock(&threadsLock);
	} else if (handle->handleType == HANDLE_TYPE_EVENT) {
		pthread_mutex_lock(&handle->eventMutex);
		result = waitForSignal(&handle->eventCVariable, &handle->eventMutex, &handle->eventState, milliseconds);
		if (result == WAIT_OBJECT_0 && handle->eventAutoReset) handle->eventState = FALSE;
		pthread_mutex_unlock(&handle->eventMutex);
	} else {
		return WAIT_FAILED;
	}
	return result;
}

BOOL GetMessage(LPMSG message, HWND window, UINT minFilter, UINT maxFilter) {
#if defined NEW_WIN32_SOUND_ENGINE
	pthread_t self = pthread_self();
	pthread_mutex_lock(&threadsLock);
	for (int i = 0; i < MAX_CREATED_THREAD; ++i) {
		HANDLE thread = threads[i];
		if (!thread || !pthread_equal(thread->threadId, self)) continue;
		while (thread->threadMessageReadIndex == thread->threadMessageWriteIndex)
			pthread_cond_wait(&thread->messageReady, &threadsLock);
		if (message) *message = thread->threadMessages[thread->threadMessageReadIndex];
		thread->threadMessageReadIndex = (thread->threadMessageReadIndex + 1) % MAX_THREAD_MESSAGES;
		pthread_mutex_unlock(&threadsLock);
		return !message || message->message != WM_QUIT;
	}
	pthread_mutex_unlock(&threadsLock);
#endif
	return FALSE;
}

BOOL PostThreadMessage(DWORD id, UINT code, WPARAM wParam, LPARAM lParam) {
#if defined NEW_WIN32_SOUND_ENGINE
	pthread_mutex_lock(&threadsLock);
	HANDLE thread = id < MAX_CREATED_THREAD ? threads[id] : NULL;
	if (thread) {
		int next = (thread->threadMessageWriteIndex + 1) % MAX_THREAD_MESSAGES;
		if (next == thread->threadMessageReadIndex) {
			pthread_mutex_unlock(&threadsLock);
			return FALSE;
		}
		thread->threadMessages[thread->threadMessageWriteIndex] =
				(MSG){ .message = code, .wParam = wParam, .lParam = lParam };
		thread->threadMessageWriteIndex = next;
		pthread_cond_signal(&thread->messageReady);
	}
	pthread_mutex_unlock(&threadsLock);
#endif
	// Sound shutdown retries until success, including after the worker exits.
	return TRUE;
}
