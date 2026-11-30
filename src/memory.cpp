#include "memory.hpp"
#include <stdlib.h>
#include <stdio.h>
#include <stdlib.h>
#include "vm.hpp"
#include "value.hpp"
void* reallocate(void* ptr, size_t old, size_t next)
{
	if (next == 0)
	{
		free(ptr);
		return NULL;
	}
	void* result = realloc(ptr, next);
	if (result == NULL)
	{
		exit(1);
	}
	return result;
}
static void free_obj(Obj* object)
{
	//printf("%p free type %d\n", (void*)object, object->type);
	switch (object->type)
	{
		case OBJ_FUNCTION:
		{
			auto func = (Function*)object;
			free_Chunk(&func->chunk);
			FREE(Function, object);
			break;
		}
		case OBJ_CLOSURE:
		{
			auto closure = (Closure*)object;
			FREE_ARRAY(Upvalue*, closure->upvalues, closure->num_upvalues);
			FREE(Closure, object);
			break;
		}
		case OBJ_UPVALUE:
		{
			FREE(Upvalue, object);
			break;
		}
		case OBJ_STRING:
		{
			ObjString* string = (ObjString*)object;
			FREE_ARRAY(char, string->chars, string->len + 1);
			FREE(ObjString, object);
			break;
		}
		case OBJ_NATIVE:
		{
			FREE(Native, object);
			break;
		}
	}
}

static void mark_map(Map* map)
{
	for (int i = 0; i < map->cap; ++i)
	{
		auto entry = &map->entries[i];
		if (entry->key != NULL)
		{
			mark_obj((Obj*)entry->key);
			mark_val(entry->value);
		}
	}
}
static void mark_roots(VM* vm)
{
	for (auto slot = vm->stack; slot < vm->top; ++slot)
	{
		mark_val(*slot);
	}
	for (int i = 0; i < vm->num_frames; ++i)
	{
		mark_obj((Obj*)vm->frames[i].closure);
	}
	for (auto upval = vm->open_upvalues; upval != NULL; upval = upval->next)
	{
		mark_obj((Obj*)upval);
	}
	mark_map(&vm->globals);
}
static void blacken_obj(Obj* obj)
{
	switch (obj->type)
	{
		case OBJ_CLOSURE:
		{
			auto closure = (Closure*)obj;
			mark_obj((Obj*)closure->func);
			for (int i = 0; i < closure->num_upvalues; ++i)
			{
				mark_obj((Obj*)closure->upvalues[i]);
			}
			break;
		}
		case OBJ_FUNCTION:
		{
			auto func = (Function*)obj;
			if (func->name != NULL) mark_obj((Obj*)func->name);
			for (int i = 0; i < func->chunk.consts.len; ++i)
			{
				mark_val(func->chunk.consts.values[i]);
			}
			break;
		}
		case OBJ_UPVALUE:
			mark_val(((Upvalue*)obj)->closed);
			break;
		case OBJ_MAP:
			mark_map((Map*)obj);
			break;
		case OBJ_STRING:
		case OBJ_NATIVE:
			break; // no outgoing references
	}
}
void mark_obj(Obj* obj)
{
	if (obj == NULL || obj->marked)
	{
		return; // already marked — also prevents infinite recursion on cycles
	}
	obj->marked = true;
	blacken_obj(obj);
}
void mark_val(Value val)
{
	if (!IS_OBJ(val))
	{
		return;
	}
	mark_obj(AS_OBJ(val));
}
static void sweep(VM* vm)
{
	Obj* previous = NULL;
	Obj* object = vm->objects;
	while (object != NULL)
	{
		if (object->marked)
		{
			object->marked = false; // reset for the next cycle
			previous = object;
			object = object->next;
		}
		else
		{
			Obj* unreached = object;
			object = object->next;
			if (previous != NULL)
				previous->next = object;
			else
				vm->objects = object;
			free_obj(unreached);
		}
	}
}
static void remove_white_strings(VM* vm)
{
	Map* map = &vm->strings;
	for (uint64_t i = 0; i < map->cap; ++i)
	{
		MapEntry* entry = &map->entries[i];
		if (entry->key != NULL && !entry->key->header.marked)
		{
			entry->key   = NULL;
			entry->value = BOOL_VAL(true);
		}
	}
}

void collect(VM* vm)
{
	mark_roots(vm);
	remove_white_strings(vm);
	sweep(vm);
}
void free_objects(VM* vm)
{
  Obj* object = vm->objects;
  while (object != NULL)
  {
    Obj* next = object->next;
    free_obj(object);
    object = next;
  }
}
