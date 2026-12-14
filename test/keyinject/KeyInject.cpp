/*
 * Copyright 2026 rainygirl. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * KeyInject -- an input_server device add-on for the end-to-end tests
 * (test/e2e.sh): key presses written to the port "koreanime-keyinject" are
 * enqueued as if typed on a keyboard, so they go through input_server's
 * input methods like real ones.
 *
 * A message on the port: its code is the key code, its data the modifiers
 * (uint32) followed by the key's UTF-8 bytes. Each becomes a B_KEY_DOWN and
 * a B_KEY_UP.
 *
 * Only for testing: e2e.sh installs it in
 * ~/config/non-packaged/add-ons/input_server/devices and removes it again.
 * Plain C++98, for gcc2.
 */

#include <InputServerDevice.h>
#include <InterfaceDefs.h>
#include <Message.h>
#include <OS.h>

#include <string.h>


static const char* const kPortName = "koreanime-keyinject";
// between key down and key up, as a quick typist
static const bigtime_t kKeyHold = 30000;


class KeyInject : public BInputServerDevice {
public:
								KeyInject();
	virtual						~KeyInject();

	virtual	status_t			InitCheck();
	virtual	status_t			Start(const char* name, void* cookie);
	virtual	status_t			Stop(const char* name, void* cookie);

private:
	static	int32				_Loop(void* data);
			void				_Run();
			void				_Enqueue(uint32 what, int32 key,
									uint32 modifiers, const char* bytes);

			port_id				fPort;
			thread_id			fThread;
};


KeyInject::KeyInject()
	:
	fPort(-1),
	fThread(-1)
{
}


KeyInject::~KeyInject()
{
	if (fPort >= 0)
		delete_port(fPort);
	if (fThread >= 0) {
		status_t result;
		wait_for_thread(fThread, &result);
	}
}


status_t
KeyInject::InitCheck()
{
	static input_device_ref sDevice = {
		(char*)"KeyInject", B_KEYBOARD_DEVICE, NULL
	};
	static input_device_ref* sDevices[2] = { &sDevice, NULL };

	fPort = create_port(32, kPortName);
	if (fPort < 0)
		return fPort;
	fThread = spawn_thread(_Loop, "keyinject", B_NORMAL_PRIORITY, this);
	if (fThread < 0)
		return fThread;
	resume_thread(fThread);
	RegisterDevices(sDevices);
	return B_OK;
}


status_t
KeyInject::Start(const char* name, void* cookie)
{
	return B_OK;
}


status_t
KeyInject::Stop(const char* name, void* cookie)
{
	return B_OK;
}


int32
KeyInject::_Loop(void* data)
{
	((KeyInject*)data)->_Run();
	return 0;
}


void
KeyInject::_Run()
{
	char buffer[68];
	int32 key;
	while (true) {
		ssize_t size = read_port(fPort, &key, buffer, sizeof(buffer) - 1);
		if (size < 0)
			break;
		if (size < 4)
			continue;
		buffer[size] = '\0';
		uint32 modifiers;
		memcpy(&modifiers, buffer, 4);
		const char* bytes = buffer + 4;
		_Enqueue(B_KEY_DOWN, key, modifiers, bytes);
		snooze(kKeyHold);
		_Enqueue(B_KEY_UP, key, modifiers, bytes);
	}
}


void
KeyInject::_Enqueue(uint32 what, int32 key, uint32 modifiers,
	const char* bytes)
{
	BMessage* message = new BMessage(what);
	message->AddInt64("when", system_time());
	message->AddInt32("key", key);
	message->AddInt32("modifiers", modifiers);
	message->AddInt32("raw_char", (unsigned char)bytes[0]);
	message->AddInt8("byte", bytes[0]);
	message->AddString("bytes", bytes);
	if (EnqueueMessage(message) != B_OK)
		delete message;
}


extern "C" _EXPORT BInputServerDevice* instantiate_input_device();


BInputServerDevice*
instantiate_input_device()
{
	return new KeyInject();
}
