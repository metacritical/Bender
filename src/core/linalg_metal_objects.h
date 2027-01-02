/* Keep Foundation object construction inside the GPU calls. Static
 * literals and typed exception tables require eager framework binding.
 * AI-authored by OpenAI GPT-6.3 Astra. */
#ifndef BENDER_LINALG_METAL_OBJECTS_H
#define BENDER_LINALG_METAL_OBJECTS_H
#import <Foundation/Foundation.h>
#import <objc/runtime.h>

static NSString *metal_string(const char *text) {
    return [NSString stringWithUTF8String:text];
}

static NSNumber *metal_int(int value) {
    return [NSNumber numberWithInt:value];
}

/* Match the original @catch (NSException *) without sending messages
 * to the thrown object. Rethrow unrelated objects in the same handler. */
static NSException *metal_exception(id value) {
    Class exception = NSException.class;
    for (Class c = object_getClass(value); c; c = class_getSuperclass(c))
        if (c == exception) return value;
    return nil;
}
#endif
