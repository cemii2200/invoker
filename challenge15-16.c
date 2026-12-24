#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <errno.h>
#include <string.h>
#include <process.h>
#include <windows.h>
// #include <stdbool.h>

typedef enum {O_OK, O_FAILED, O_BAD_VALUE, O_PERMISSION_DENIED, O_NOT_FOUND, O_OVEFLOW, O_OOB, O_NULL_VALUE} operation_stat;

// typedef enum {false, true} bool;

typedef enum {STAT_READY, STAT_BUSY, STAT_FAILED} record_status;

typedef enum {MEMORY_NOT_DEFINED, MEMORY_FREE, MEMORY_USED} memory_status;

typedef enum {OPER_ADD, OPER_UPDATE, OPER_DELETE, OPER_LIST, OPER_FIND} oper_stat;

typedef struct {uint32_t id; char name[32]; record_status stat; memory_status mem_stat; size_t generation;} record;

typedef struct {size_t index; size_t generation; memory_status mem_stat;} handle_info;

typedef struct hash_info {uint32_t id; size_t index; struct hash_info *prev; struct hash_info *next;} hash_info;

typedef struct {hash_info **hi; size_t length; size_t capacity;} hash_table;

typedef struct {record *records; size_t length; size_t capacity; hash_table ht;} record_table;

typedef struct {record_table rt; char raw_data[50]; SRWLOCK lock;} all_data;

typedef struct {uint32_t id; oper_stat stat; LARGE_INTEGER invok; LARGE_INTEGER line; LARGE_INTEGER response} linearizabilyty_info;

typedef struct {all_data *ad; char raw_data2[50]; size_t raw_length; linearizabilyty_info l_info[50]; size_t l_counter;} mmq;

typedef struct {HANDLE hand; DWORD thread_num; size_t counter;} thread_info;

// =-=-=-=-=-=-=-=-=-=function pointer =-=-=-=-=-=-=-
typedef struct {char *name; unsigned (__stdcall *oper)(void *);} operation_fun_pointer;
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=


char *get_is_stat_s(record_status r)
{
    switch(r)
    {
        case STAT_READY : return "READY";
        case STAT_BUSY : return "BUSY";
        case STAT_FAILED : return "FAILED";

        default : return "UNKNOWN";
    }
}
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=
int safe_add(size_t n1, size_t n2, size_t *res)
{
    if(res == NULL) return O_NULL_VALUE;
    if(SIZE_MAX - n1 < n2) return O_OVEFLOW;
    *res = n1 + n2;
    return O_OK;
}
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=
int safe_mul(size_t n1, size_t n2, size_t *res)
{
    if(res == NULL) return O_NULL_VALUE;
    if((n1 != 0 ) && ((SIZE_MAX / n1) < n2)) return O_OVEFLOW;
    *res = n1 * n2;
    return O_OK;
}
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=
size_t hash_func(uint32_t id, size_t capa)
{
    return (size_t)id % capa;
}
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=
int id_parser(char *raw_id, uint32_t *id)
{
    if(raw_id == NULL || id == NULL) return O_NULL_VALUE;
    if(memchr(raw_id, '\0', 11) == NULL) return O_BAD_VALUE;
    if(memchr(raw_id, '-', 10) != NULL) return O_BAD_VALUE;
    char *endptr;
    errno = 0;
    unsigned long t_id = strtoul(raw_id, &endptr, 10);
    if(errno == ERANGE) return O_OVEFLOW;
    if((endptr == raw_id) || (*endptr != '\0')) return O_BAD_VALUE;
    if(t_id > UINT32_MAX) return O_OVEFLOW;
    *id = (uint32_t)t_id;
    return O_OK;
}
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=
int raw_data_parser(record *rec, const char *raw_data, size_t raw_data_length)
{
    if(rec == NULL || raw_data == NULL) return O_NULL_VALUE;
    if((raw_data_length != 0) && (memchr(raw_data, '\0', raw_data_length+1) == NULL)) return O_BAD_VALUE;
    size_t raw_data_counter = 0;
    char temp_id[11];
    size_t data_counter = 0;
    while((raw_data_counter <= raw_data_length) && (*(raw_data+raw_data_counter) != ' '))
    {
        if((data_counter > 9)) return O_BAD_VALUE;
        temp_id[data_counter] = *(raw_data+raw_data_counter);
        data_counter ++;
        raw_data_counter ++;
    }
    temp_id[data_counter] = '\0';
    if(id_parser(temp_id, &rec->id) != O_OK) return O_BAD_VALUE;
    if(rec->id == 0) return O_BAD_VALUE;
    data_counter = 0;
    raw_data_counter ++;
    while((raw_data_counter <= raw_data_length) && (*(raw_data + raw_data_counter) != ' '))
    {
        if(data_counter > 30) return O_BAD_VALUE;
        rec->name[data_counter] = *(raw_data + raw_data_counter);
        raw_data_counter ++;
        data_counter ++;
    }
    rec->name[data_counter] = '\0';
    raw_data_counter ++;
    data_counter = 0;
    char t_stat[10];
    while((raw_data_counter <= raw_data_length) && (*(raw_data + raw_data_counter) != '\0') && (*(raw_data + raw_data_counter) != EOF))
    {
        if(data_counter > 8) return O_BAD_VALUE;
        t_stat[data_counter] = *(raw_data + raw_data_counter);
        raw_data_counter ++;
        data_counter ++;
    }
    if((*(raw_data + raw_data_counter) != '\0')) return O_BAD_VALUE;
    t_stat[data_counter] = '\0';
    if(strcmp(t_stat, "READY") == 0)
    {
        rec->stat = STAT_READY;
        return O_OK;
    }
    else if(strcmp(t_stat, "BUSY") == 0)
    {
        rec->stat = STAT_BUSY;
        return O_OK;
    }
    else if(strcmp(t_stat, "FAILED") == 0)
    {
        rec->stat = STAT_FAILED;
        return O_OK;
    }
    else return O_BAD_VALUE;
}
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=
int rec_memory_allocator(record_table *rt)
{
    if(rt == NULL) return O_NULL_VALUE;
    if(rt->length != 0) return O_BAD_VALUE;
    if(rt->capacity == 0) rt->capacity = 2;
    size_t t_capa;
    if(safe_mul(rt->capacity, sizeof(record), &t_capa) != O_OK) return O_OVEFLOW;
    rt->records = calloc(rt->capacity, sizeof(record));
    if(rt->records == NULL) return O_FAILED;
    // size_t t_capa2;
    // if(safe_mul(rt->capacity, 2, &t_capa2) != O_OK)
    // {
    //     free(rt->records);
    //     rt->records = NULL;
    //     return O_OVEFLOW;
    // }
    size_t t_capa3;
    if(safe_mul(rt->capacity, sizeof(hash_info *), &t_capa3) != O_OK)
    {
        free(rt->records);
        rt->records = NULL;
        return O_OVEFLOW;
    }
    rt->ht.hi = calloc(rt->capacity, sizeof(hash_info *));
    if(rt->ht.hi == NULL)
    {
        free(rt->records);
        rt->records = NULL;
        return O_OVEFLOW;
    }
    rt->ht.capacity = rt->capacity;
    return O_OK;
}
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=
int hash_memory_resize(record_table *rt, size_t temp1)
{
    if(rt == NULL) return O_NULL_VALUE;
    size_t temp1_1;
    if(safe_add(temp1, 2, &temp1_1) != O_OK) return O_OVEFLOW;
    size_t temp1_2;
    if(safe_mul(temp1_1, sizeof(hash_info *), &temp1_2) != O_OK) return O_OVEFLOW;
    hash_info **tt1 = realloc(rt->ht.hi, temp1_2);
    if(tt1 == NULL) return O_FAILED;
    rt->ht.hi = tt1;
    rt->ht.capacity = temp1_1;
    return O_OK;
}
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=
int free_hash(record_table *rt)
{
    if(rt == NULL) return O_NULL_VALUE;
    
    for(size_t i = 0; i < rt->ht.capacity; i++)
    {
        hash_info *current = rt->ht.hi[i];
        if(current == NULL) continue;
        while(current->next != NULL)
        {
            hash_info *temp_curr = current;
            current = current->next;
            free(temp_curr);
        }
        free(current);
    }
    free(rt->ht.hi);
    rt->ht.hi = NULL;
    rt->ht.capacity = 0;
    rt->ht.length = 0;

    return O_OK;
}
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=
int rec_memory_resize(record_table *rt)
{
    if((rt == NULL) || (rt->records == NULL) || (rt->ht.hi == NULL)) return O_NULL_VALUE;
    if((rt->capacity == 0) || (rt->ht.capacity == 0)) return O_BAD_VALUE;
    if(rt->length > rt->capacity) return O_OOB;
    size_t temp1;
    if(safe_mul(rt->capacity, 2, &temp1) != O_OK) return O_OVEFLOW;
    // size_t temp2;
    // if(safe_mul(temp1, sizeof(record), &temp2) != O_OK) return O_OVEFLOW;
    // record *tt1 = realloc(rt->records, temp2);
    // if(tt1 == NULL) return O_FAILED;
    // if(hash_memory_resize(rt, temp1) != O_OK)
    // {
    //     free(tt1);
    //     return O_FAILED;
    // }
    // rt->records = tt1;
    // rt->capacity = temp1;
    record_table temp_rt = {0};
    temp_rt.capacity = temp1;
    if(rec_memory_allocator(&temp_rt) != O_OK) return O_FAILED;
    
    size_t qqpp;
    if(safe_mul(sizeof(record), rt->length, &qqpp) != O_OK)
    {
        free(temp_rt.records);
        free_hash(&temp_rt);
        return O_OVEFLOW;
    }
    memcpy(temp_rt.records, rt->records, (qqpp));
    // memcpy(temp_rt.ht.hi, rt->ht.hi, (sizeof(hash_info) * rt->ht.length));



    for(size_t i = 0; i < rt->length; i++)
    {
        if(rt->records[i].mem_stat != MEMORY_USED) continue;
        size_t bucket_number = hash_func(temp_rt.records[i].id, temp_rt.ht.capacity);
        if(temp_rt.ht.hi[bucket_number] == NULL)
        {
            temp_rt.ht.hi[bucket_number] = malloc(sizeof(hash_info));
            if(temp_rt.ht.hi[bucket_number] == NULL)
            {
                free(temp_rt.records);
                free_hash(&temp_rt);
                return O_FAILED;
            }
            temp_rt.ht.hi[bucket_number]->id = temp_rt.records[i].id;
            temp_rt.ht.hi[bucket_number]->index = i;
            temp_rt.ht.hi[bucket_number]->next = NULL;
            temp_rt.ht.hi[bucket_number]->prev = NULL;
            temp_rt.ht.length ++;
            continue;
        }
        hash_info *current = temp_rt.ht.hi[bucket_number];
        while(current->next != NULL)
        {
            current = current->next;
        }
        current->next = malloc(sizeof(hash_info));
        if(current->next == NULL)
        {
            free(temp_rt.records);
            free_hash(&temp_rt);
            return O_FAILED;
        }
        current->next->prev = current;
        current = current->next;
        current->id = temp_rt.records[i].id;
        current->index = i;
        current->next = NULL;
        temp_rt.ht.length ++;
    }

    free(rt->records);
    // free(rt->ht.hi);
    free_hash(rt);

    rt->records = temp_rt.records;
    rt->ht.hi = temp_rt.ht.hi;
    rt->capacity = temp_rt.capacity;
    rt->ht.capacity = temp_rt.ht.capacity;
    rt->ht.length = temp_rt.ht.length;
    return O_OK;
    
}
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=
int find(const record_table *rt, char *raw_data, const uint32_t *id, handle_info *handle, LARGE_INTEGER *line)
{
    if(rt == NULL) return O_NULL_VALUE;
    if((rt->capacity == 0) || (rt->ht.capacity == 0)) return O_BAD_VALUE;
    
    if(raw_data != NULL && id == NULL && line != NULL)
    {
        if(rt->length == 0)
        {
            printf("table is emty !!!\n");
            QueryPerformanceCounter(line);
            return O_NOT_FOUND;
        }
        // record tem_rec = {0};
        uint32_t tt1;
        int res = id_parser(raw_data, &tt1);
        if(res == O_FAILED) return res;
        
        if(res != O_OK)
        {
            printf("doooooops;\n");
            printf("invalid data!!! \n");
            QueryPerformanceCounter(line);
            return res;
        }
        size_t ind = hash_func(tt1, rt->ht.capacity);
        if(rt->ht.hi[ind] == NULL) return O_NULL_VALUE;
        hash_info *current = rt->ht.hi[ind];
        while(current != NULL && (current->id != tt1))
        {    
            current = current->next;
        }
        if((current != NULL) && (current->next == NULL) && (current->id != tt1))
        {
            printf("not found !!!\n");
            // printf("not found1231233232131232 !!!\n");
            QueryPerformanceCounter(line);
            return O_NOT_FOUND;
        }
        if(current == NULL)
        {
            QueryPerformanceCounter(line);
            return O_NOT_FOUND;
        }
        if(current->id == tt1)
        {
            size_t qqpp = current->index;
            if(rt->records[qqpp].id != tt1) return O_FAILED;
            // handle->generation = rt->records[qqpp].generation;
            // handle->index = current->index;
            // handle->mem_stat = rt->records[qqpp].mem_stat;
            printf("record found \n\n%-10u\t|\t%-32s\t|\t%10s\n", rt->records[qqpp].id, rt->records[qqpp].name, get_is_stat_s(rt->records[qqpp].stat));
            QueryPerformanceCounter(line);
            return O_OK;
        }
    }
    if((raw_data == NULL) && (id != NULL) && (handle != NULL))
    {
        size_t ind = hash_func(*id, rt->ht.capacity);
        if((rt->ht.hi[ind]) == NULL)
        {
            QueryPerformanceCounter(line);
            // printf("123456\n");
            return O_NOT_FOUND;
        }
        hash_info *current = rt->ht.hi[ind];
        while((current != NULL) && (current->id != *id))
        {
            current = current->next;
        }
        if(current == NULL)
        {
            // printf("222222\n");
            QueryPerformanceCounter(line);
            return O_NOT_FOUND;
        } 
        if(current->id == *id)
        {
            size_t qqpp = current->index;
            if(rt->records[qqpp].id != *id) return O_FAILED;
            handle->generation = rt->records[qqpp].generation;
            handle->index = current->index;
            handle->mem_stat = rt->records[qqpp].mem_stat;
            QueryPerformanceCounter(line);
            return O_OK;
        }
    }
    QueryPerformanceCounter(line);
    return O_NOT_FOUND;
}
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=
int add(record_table *rt, char *raw_data, LARGE_INTEGER *line)
{
    if(rt == NULL || raw_data == NULL) return O_NULL_VALUE;
    int res;
    
    record temp_rt = {0};
    res = raw_data_parser(&temp_rt, raw_data, strlen(raw_data));
    if((res == O_FAILED)) return res;
    if((res == O_BAD_VALUE) || (res == O_OVEFLOW))
    {
        printf("invalid input\nexample : add ID NAME STAT\n");
        return O_OK;
    }

    handle_info handle;
    res = find(rt, NULL, &temp_rt.id, &handle, NULL);
    if(res == O_OK)
    {
        printf("duppicate handle err !!!\n");
        QueryPerformanceCounter(line);
        return O_BAD_VALUE;
    }
    if(res != O_NOT_FOUND) return res;
    
    if(rt->length >= rt->capacity)
    {
        res = rec_memory_resize(rt);
        if(res != O_OK) return res;
    }
    // =-=-=--=-=-=-=-=-=-
    size_t test = 0;
    
    for(size_t i = 0; i < rt->length; i++)
    {
        if(rt->records[i].mem_stat == MEMORY_NOT_DEFINED) break;
        if(rt->records[i].mem_stat == MEMORY_FREE)
        {
            rt->records[i].id = temp_rt.id;
            rt->records[i].mem_stat = MEMORY_USED;
            memcpy(rt->records[i].name, temp_rt.name, strlen(temp_rt.name)+1);
            rt->records[i].stat = temp_rt.stat;
            rt->records[i].generation = 1;
            test = i;
            goto hash_time;
        }
    }

    if(test == 0)
    {
        rt->records[rt->length].id = temp_rt.id;
        rt->records[rt->length].mem_stat = MEMORY_USED;
        memcpy(rt->records[rt->length].name, temp_rt.name, strlen(temp_rt.name)+1);
        rt->records[rt->length].stat = temp_rt.stat;
        rt->records[rt->length].generation = 1;
        test = rt->length;
        rt->length ++;
    }
    size_t ind;

hash_time:
    ind = hash_func(rt->records[test].id, rt->ht.capacity);
    if(rt->ht.hi[ind] == NULL)
    {
        rt->ht.hi[ind] =  calloc(1, sizeof(hash_info));
        if(rt->ht.hi[ind] == NULL) return O_FAILED;
        rt->ht.hi[ind]->id = rt->records[test].id;
        rt->ht.hi[ind]->index = test;
        rt->ht.hi[ind]->next = NULL;
        rt->ht.hi[ind]->prev = NULL;
        rt->ht.length ++;
        QueryPerformanceCounter(line);
        printf("successfully added \n");
        return O_OK;
    }
    hash_info *current = rt->ht.hi[ind];
    while(current->next != NULL)
    {
        current = current->next;
    }

    current->next = calloc(1, sizeof(hash_info));
    if(current->next == NULL) return O_FAILED;
    hash_info * temp_cur = current;
    current = current->next;
    current->id = rt->records[test].id;
    current->index = test;
    current->next = NULL;
    current->prev = temp_cur;
    rt->ht.length ++;
    QueryPerformanceCounter(line);
    printf("successfully added\n");
    return O_OK;

}
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=
int list(const record_table *rt, LARGE_INTEGER *line)
{
    if(rt == NULL) return O_NULL_VALUE;
    if(rt->capacity == 0 && rt->length == 0) return O_BAD_VALUE;

    printf("\n\n%-10s\t|\t%-32s\t|\t%10s\n", "ID", "NAME", "STATUS");
    for(size_t i = 0; i < rt->length; i++)
    {
        if(rt->records[i].mem_stat == MEMORY_USED)
        {
            printf("%-10u\t|\t%-32s\t|\t%10s\n", rt->records[i].id, rt->records[i].name, get_is_stat_s(rt->records[i].stat));
        }
        
    }
    QueryPerformanceCounter(line);
    return O_OK;
}
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=
int update(record_table *rt, char *raw_data, LARGE_INTEGER *line)
{
    if(rt == NULL || raw_data == NULL) return O_NULL_VALUE;
    record temp_rec = {0};
    int res = raw_data_parser(&temp_rec, raw_data, strlen(raw_data));
    if(res != O_OK) return res;
    handle_info handle;
    res = find(rt, NULL, &temp_rec.id, &handle, NULL);
    if(res == O_NOT_FOUND)
    {
        printf("not found !!!!!!!!!!!!!\n");
        QueryPerformanceCounter(line);
        return O_NOT_FOUND;
    }
    if((res != O_NOT_FOUND) && (res != O_OK)) return res;
    if((rt->records[handle.index].generation != handle.generation) || (rt->records[handle.index].mem_stat != handle.mem_stat)) return O_PERMISSION_DENIED;
    rt->records[handle.index].stat = temp_rec.stat;
    memcpy(rt->records[handle.index].name, temp_rec.name, strlen(temp_rec.name)+1);
    printf("update successfully\n");
    QueryPerformanceCounter(line);
    return O_OK;
}
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=
int delete(record_table *rt, char *raw_data, LARGE_INTEGER *line)
{
    if(rt == NULL || raw_data == NULL) return O_NULL_VALUE;
    if(rt->length == 0 || rt->capacity == 0) return O_BAD_VALUE;

    record temp_rec = {0};
    int res = raw_data_parser(&temp_rec, raw_data, strlen(raw_data));
    if(res != O_OK)
    {
        printf("invalid data!!\n");
        QueryPerformanceCounter(line);
        return O_BAD_VALUE;
    }

    handle_info handle;
    res = find(rt, NULL, &temp_rec.id, &handle, NULL);
    if(res == O_NOT_FOUND)
    {
        printf("not found\n");
        QueryPerformanceCounter(line);
        return O_NOT_FOUND;
    }
    if(res != O_NOT_FOUND && res != O_OK) return res;

    if(handle.index >= rt->length) return O_BAD_VALUE;
    if((rt->records[handle.index].generation != handle.generation) || (rt->records[handle.index].mem_stat != handle.mem_stat)) return O_PERMISSION_DENIED;
    rt->records[handle.index].generation ++;
    
    //delete hash
    
    size_t ind = hash_func(rt->records[handle.index].id, rt->ht.capacity);
    if(rt->ht.hi[ind] == NULL) return O_FAILED;
    hash_info *current = rt->ht.hi[ind];
    int orrr = 0;
    while((current != NULL) && (current->id != rt->records[handle.index].id))
    {
        if(rt->records[handle.index].id == current->id) orrr ++;
        current = current->next;
    }
    hash_info * temp_prev;
    if(current == NULL) return O_FAILED;
    if(current->prev != NULL)
    {
        temp_prev = current->prev;
        temp_prev->next = current->next;
    }
    if(current->next != NULL)
    {
        current->next->prev = temp_prev;
    }
    if(current->prev == NULL)
    {
        rt->ht.hi[ind] = current->next;
    }
    rt->records[handle.index].mem_stat = MEMORY_FREE;
    free(current);
    rt->ht.length --;
    printf("delete successfully\n");
    QueryPerformanceCounter(line);
    return O_OK;

}
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=
unsigned __stdcall op_handle_add(void *my_q2)
{
    mmq *my_q22 = my_q2;
    AcquireSRWLockExclusive(&my_q22->ad->lock);
    int res = add(&my_q22->ad->rt, my_q22->raw_data2, my_q22->l_info[my_q22->l_counter].line);
    ReleaseSRWLockExclusive(&my_q22->ad->lock);
    return res;
}
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=
unsigned __stdcall op_handle_update(void *my_q2)
{
    mmq *my_q22 = my_q2;
    AcquireSRWLockExclusive(&my_q22->ad->lock);
    int res = update(&my_q22->ad->rt, my_q22->raw_data2);
    ReleaseSRWLockExclusive(&my_q22->ad->lock);
    return res;
}
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=
unsigned __stdcall op_handle_delete(void *my_q2)
{
    mmq *my_q22 = my_q2;
    AcquireSRWLockExclusive(&my_q22->ad->lock);
    int res = delete(&my_q22->ad->rt, my_q22->raw_data2);
    ReleaseSRWLockExclusive(&my_q22->ad->lock);
    return res;
}
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=
unsigned __stdcall op_handle_list(void *my_q2)
{
    mmq *my_q22 = my_q2;
    AcquireSRWLockShared(&my_q22->ad->lock);
    int res = list(&my_q22->ad->rt);
    ReleaseSRWLockShared(&my_q22->ad->lock);
    return res;
}
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=
unsigned __stdcall op_handle_find(void *my_q2)
{
    mmq *my_q22 = my_q2;
    AcquireSRWLockShared(&my_q22->ad->lock);
    int res = find(&my_q22->ad->rt, my_q22->raw_data2, NULL, NULL);
    ReleaseSRWLockShared(&my_q22->ad->lock);
    return res;
}
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=
unsigned int _stdcall oper_parser(void *my_q2)
{
    mmq *my_q = my_q2;
    if(my_q == NULL || my_q->raw_data2 == NULL) return O_NULL_VALUE;
    if(memchr(my_q->raw_data2, '\0', my_q->raw_length+1) == NULL) return O_BAD_VALUE;
    operation_fun_pointer qqpp[5] = 
    {
        {"add", &op_handle_add},
        {"update", &op_handle_update},
        {"delete", &op_handle_delete},
        {"list", &op_handle_list},
        {"find", &op_handle_find}
    };
    char opp[10];
    int counter = 0;
    while((my_q->raw_data2[counter] != ' ') && (counter < 10))
    {
        opp[counter] = my_q->raw_data2[counter];
        counter ++;
    }
    opp[counter] = '\0';
    // char raw_data[strlen(my_q->raw_data2)+1];
    if(strcmp(opp, "list") != 0)
    {
        counter ++;
        size_t raw_counter = 0;
        while((my_q->raw_data2[counter] != '\0') && ((size_t)counter < strlen(my_q->raw_data2)))
        {
            my_q->raw_data2[raw_counter] = my_q->raw_data2[counter];
            raw_counter ++;
            counter ++;
        }
        my_q->raw_data2[raw_counter] = '\0';
        my_q->raw_length = strlen(my_q->raw_data2);
    }
    // thread_info medus[100] = 0;
    for(size_t i = 0; i < (sizeof(qqpp) / sizeof(qqpp[0])); i++)
    {
        if(strcmp(opp, qqpp[i].name) == 0)
        {
            unsigned int temoer;
            uintptr_t awp = _beginthreadex(NULL, 0, qqpp[i].oper, my_q, 0, &temoer);
            if(awp == 0) return O_FAILED;
            HANDLE tep_hand = (HANDLE)awp;

            if(WaitForSingleObject(tep_hand, INFINITE) == WAIT_OBJECT_0)
            {
                DWORD batman;
                GetExitCodeThread(tep_hand, &batman);
                if(batman == O_FAILED)
                {
                    CloseHandle(tep_hand);
                    free(my_q2);
                    return O_OK;
                }
            }
            
            CloseHandle(tep_hand);
            // int res = qqpp[i].oper(rt, raw_data);
            // if(res == O_FAILED || res == O_NULL_VALUE) return res;
            free(my_q2);
            return O_OK;
        }
    }
    printf("invalid command !!\n");
    free(my_q2);
    return O_OK;
}
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=
int main(void)
{
    // record_table rt = {0};
    
    all_data ad = {0};
    InitializeSRWLock(&ad.lock);
    int res = rec_memory_allocator(&ad.rt);
    if(res != O_OK) return res;

    uintptr_t org_handle;
    unsigned int temper;
    // HANDLE h_handle;
    HANDLE handles[100] = {0};
    size_t counter = 0;
    while(1)
    {
        char raw_data[50];
        if(fgets(raw_data, sizeof(raw_data)-1, stdin) == NULL) return O_FAILED;
        char *t = memchr(raw_data, '\n', strlen(raw_data));
        if(t == NULL)
        {
            int ch;
            while((ch = getchar()) != '\n' && (ch != EOF))
            {
                
            }
        }
        else *t = '\0';
        mmq *my_mmq = calloc(1, sizeof(mmq));
        if(my_mmq == NULL) return O_FAILED;
        my_mmq->ad = &ad;
        memcpy(my_mmq->raw_data2, raw_data, strlen(raw_data)+1);
        my_mmq->raw_length = strlen(my_mmq->raw_data2);
        if(strcmp(raw_data, "stop") == 0) goto cleanup;
        // memcpy(ad.raw_data, raw_data, strlen(raw_data)+1);

        org_handle = _beginthreadex(NULL, 0, &oper_parser, my_mmq, 0, &temper);
        if(org_handle == 0) goto cleanup;
        handles[counter++] = (HANDLE)org_handle;
        DWORD taghi;
        // if(!GetExitCodeThread(h_handle, &taghi)) goto cleanup;
        // res = oper_parser(&ad, raw_data, strlen(raw_data)+1);
        // if(taghi < INT32_MAX)
        // {
        //     res = (int)taghi;
        // }
        // else
        // {
        //     printf("IAM ....\n");
        //     goto cleanup;
        // }
        // if(res != O_OK && res != O_BAD_VALUE) goto cleanup;
        for(size_t i = 0; i < counter; i++)
        {
            if(handles[i] != NULL)
            {
                if(WaitForSingleObject(handles[i], 0) == WAIT_OBJECT_0)
                {
                    DWORD temp1;
                    if(GetExitCodeThread(handles[i], &temp1))
                    {
                        if(temp1 == O_FAILED || temp1 == O_NULL_VALUE) printf("ERR : %d", temp1);
                    }
                    CloseHandle(handles[i]);
                    handles[i] = NULL;
                }
                

            }
        }
    }    

cleanup:

    // WaitForSingleObject(h_handle, INFINITE);
    // CloseHandle(h_handle);
    free(ad.rt.records);
    free_hash(&ad.rt);

    return res;
}
//-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=--=-=



//=-=-=-=-=-==-=-=-=-=-=-=-=-=-- this is force request for lock

// if (TryAcquireSRWLockShared(&ad->lock))
// {
//     list(&ad->rt);

//     ReleaseSRWLockShared(&ad->lock);
// }
// else
// {
//     printf("Lock is busy!\n");
// }