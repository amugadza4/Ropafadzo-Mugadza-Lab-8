#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>
#include "list.h"
#include "util.h"

void TOUPPER(char * arr){
    for(int i=0;i<strlen(arr);i++){
        arr[i] = toupper(arr[i]);
    }
}

void get_input(char *args[], int input[][2], int *n, int *size, int *policy) 
{
    FILE *input_file = fopen(args[1], "r");
    if (!input_file) {
        fprintf(stderr, "Error: Invalid filepath\n");
        fflush(stdout);
        exit(0);
    }

    parse_file(input_file, input, n, size);

    fclose(input_file);

    TOUPPER(args[2]);

    if((strcmp(args[2],"-F") == 0) || (strcmp(args[2],"-FIFO") == 0))
        *policy = 1;
    else if((strcmp(args[2],"-B") == 0) || (strcmp(args[2],"-BESTFIT") == 0))
        *policy = 2;
    else if((strcmp(args[2],"-W") == 0) || (strcmp(args[2],"-WORSTFIT") == 0))
        *policy = 3;
    else {
       printf("usage: ./mmu <input file> -{F | B | W }  \n(F=FIFO | B=BESTFIT | W-WORSTFIT)\n");
       exit(1);
    }

}

/* Allocate memory from freelist and place into alloclist according to policy:
 * policy: 1 = FIFO (First Fit), 2 = BESTFIT, 3 = WORSTFIT
 *
 * Uses freelist and alloclist directly (manipulates list_t->head nodes).
 */
void allocate_memory(list_t * freelist, list_t * alloclist, int pid, int blocksize, int policy) {

    if (!freelist || !alloclist || blocksize <= 0) return;

    node_t *cur = freelist->head;
    node_t *prev = NULL;
    node_t *best_prev = NULL;
    node_t *best_cur = NULL;

    int cur_size;
    int best_size = -1;   // for best fit: smallest sufficient
    int worst_size = -1;  // for worst fit: largest sufficient

    /* Search depending on policy */
    if (policy == 1) {
        /* First fit: first node with size >= blocksize */
        while (cur) {
            cur_size = (cur->blk->end - cur->blk->start + 1);
            if (cur_size >= blocksize) break;
            prev = cur;
            cur = cur->next;
        }
        best_cur = cur;
        best_prev = prev;
    } else if (policy == 2) {
        /* Best fit: smallest block that fits */
        cur = freelist->head;
        prev = NULL;
        while (cur) {
            cur_size = (cur->blk->end - cur->blk->start + 1);
            if (cur_size >= blocksize) {
                if (best_cur == NULL || cur_size < best_size) {
                    best_cur = cur;
                    best_prev = prev;
                    best_size = cur_size;
                }
            }
            prev = cur;
            cur = cur->next;
        }
    } else if (policy == 3) {
        /* Worst fit: largest block that fits */
        cur = freelist->head;
        prev = NULL;
        while (cur) {
            cur_size = (cur->blk->end - cur->blk->start + 1);
            if (cur_size >= blocksize) {
                if (best_cur == NULL || cur_size > worst_size) {
                    best_cur = cur;
                    best_prev = prev;
                    worst_size = cur_size;
                }
            }
            prev = cur;
            cur = cur->next;
        }
    } else {
        printf("Error: Unknown policy\n");
        return;
    }

    if (best_cur == NULL) {
        printf("Error: Not Enough Memory\n");
        return;
    }

    /* Remove best_cur node from freelist (detach the node) */
    if (best_prev == NULL) {
        freelist->head = best_cur->next;
    } else {
        best_prev->next = best_cur->next;
    }

    /* Save original endpoints, and free the removed node structure but keep its block data */
    int orig_start = best_cur->blk->start;
    int orig_end   = best_cur->blk->end;
    /* take ownership of the block pointer from node */
    block_t *free_blk = best_cur->blk;
    free(best_cur); /* free the node only, we will reuse free_blk or free it below */

    /* Create allocated block */
    block_t *alloc_blk = malloc(sizeof(block_t));
    if (!alloc_blk) { perror("malloc"); exit(1); }
    alloc_blk->pid = pid;
    alloc_blk->start = orig_start;
    alloc_blk->end = orig_start + blocksize - 1;

    /* Insert allocated block into allocated list sorted by address */
    list_add_ascending_by_address(alloclist, alloc_blk);

    /* If there is remaining fragment after allocation, create fragment and insert into free list by policy */
    if (alloc_blk->end < orig_end) {
        block_t *frag = malloc(sizeof(block_t));
        if (!frag) { perror("malloc"); exit(1); }
        frag->pid = 0; /* free */
        frag->start = alloc_blk->end + 1;
        frag->end = orig_end;

        /* free original free_blk (we no longer need it) */
        free(free_blk);

        /* Insert fragment using policy */
        if (policy == 1) {
            list_add_to_back(freelist, frag);
        } else if (policy == 2) {
            list_add_ascending_by_blocksize(freelist, frag);
        } else { /* policy == 3 */
            list_add_descending_by_blocksize(freelist, frag);
        }
    } else {
        /* exact fit: free the original block pointer (no fragment) */
        free(free_blk);
    }
}

void deallocate_memory(list_t * alloclist, list_t * freelist, int pid, int policy) {
    if (!alloclist || !freelist) return;

    node_t *cur = alloclist->head;
    node_t *prev = NULL;
    while (cur) {
        if (cur->blk && cur->blk->pid == pid) break;
        prev = cur;
        cur = cur->next;
    }

    if (!cur) {
        printf("Error: Can't locate Memory Used by PID: %d\n", pid);
        return;
    }

    /* detach node cur from allocated list */
    if (prev == NULL) alloclist->head = cur->next;
    else prev->next = cur->next;

    block_t *blk = cur->blk;
    free(cur); /* free node struct, keep blk pointer */

    /* mark block as free */
    blk->pid = 0;

    /* insert blk into freelist according to policy */
    if (policy == 1) {
        list_add_to_back(freelist, blk);
    } else if (policy == 2) {
        list_add_ascending_by_blocksize(freelist, blk);
    } else {
        list_add_descending_by_blocksize(freelist, blk);
    }
}

list_t* coalese_memory(list_t * list){
  list_t *temp_list = list_alloc();
  block_t *blk;

  while((blk = list_remove_from_front(list)) != NULL) {  // sort the list in ascending order by address
        list_add_ascending_by_address(temp_list, blk);
  }

  // try to combine physically adjacent blocks

  list_coalese_nodes(temp_list);

  return temp_list;
}

void print_list(list_t * list, char * message){
    node_t *current = list->head;
    block_t *blk;
    int i = 0;

    printf("%s:\n", message);

    while(current != NULL){
        blk = current->blk;
        printf("Block %d:\t START: %d\t END: %d", i, blk->start, blk->end);

        if(blk->pid != 0)
            printf("\t PID: %d\n", blk->pid);
        else
            printf("\n");

        current = current->next;
        i += 1;
    }
}

/* DO NOT MODIFY */
int main(int argc, char *argv[])
{
   int PARTITION_SIZE, inputdata[200][2], N = 0, Memory_Mgt_Policy;

   list_t *FREE_LIST = list_alloc();   // list that holds all free blocks (PID is always zero)
   list_t *ALLOC_LIST = list_alloc();  // list that holds all allocated blocks
   int i;

   if(argc != 3) {
       printf("usage: ./mmu <input file> -{F | B | W }  \n(F=FIFO | B=BESTFIT | W-WORSTFIT)\n");
       exit(1);
   }

   get_input(argv, inputdata, &N, &PARTITION_SIZE, &Memory_Mgt_Policy);

   // Allocated the initial partition of size PARTITION_SIZE

   block_t * partition = malloc(sizeof(block_t));   // create the partition meta data
   partition->start = 0;
   partition->end = PARTITION_SIZE + partition->start - 1;
   partition->pid = 0; /* mark as free */

   list_add_to_front(FREE_LIST, partition);          // add partition to free list

   for(i = 0; i < N; i++) // loop through all the input data and simulate a memory management policy
   {
       printf("************************\n");
       if(inputdata[i][0] != -99999 && inputdata[i][0] > 0) {
             printf("ALLOCATE: %d FROM PID: %d\n", inputdata[i][1], inputdata[i][0]);
             allocate_memory(FREE_LIST, ALLOC_LIST, inputdata[i][0], inputdata[i][1], Memory_Mgt_Policy);
       }
       else if (inputdata[i][0] != -99999 && inputdata[i][0] < 0) {
             printf("DEALLOCATE MEM: PID %d\n", abs(inputdata[i][0]));
             deallocate_memory(ALLOC_LIST, FREE_LIST, abs(inputdata[i][0]), Memory_Mgt_Policy);
       }
       else {
             printf("COALESCE/COMPACT\n");
             FREE_LIST = coalese_memory(FREE_LIST);
       }

       printf("************************\n");
       print_list(FREE_LIST, "Free Memory");
       print_list(ALLOC_LIST,"\nAllocated Memory");
       printf("\n\n");
   }

   list_free(FREE_LIST);
   list_free(ALLOC_LIST);

   return 0;
}
