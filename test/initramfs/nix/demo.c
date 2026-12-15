// SPDX-License-Identifier: MPL-2.0

#include <unistd.h>

int counter = 0;

__attribute__((noinline)) void bump(void)
{
	counter++;
}

int main(void)
{
	for (;;) {
		bump();
		sleep(1);
	}
}
