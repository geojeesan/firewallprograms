/* A threaded server in the internet domain using TCP
   The port number is passed as an argument */
#include <stdio.h>
#include <sys/types.h> 
#include <sys/socket.h>
#include <netinet/in.h>
#include <ctype.h>
#include <stdlib.h>
#include <strings.h>
#include <unistd.h>
#include <pthread.h>
#include <string.h>

#define BUFFERLENGTH 1024

#define THREAD_IN_USE 0
#define THREAD_FINISHED 1
#define THREAD_AVAILABLE 2
#define THREADS_ALLOCATED 10

#define MAX_IP_LENGTH 15
#define MAX_PORT_LENGTH 5

/* displays error messages from system calls */
void error(char *msg)
{
    perror(msg);
    exit(1);
};

struct threadArgs_t {
    int newsockfd;
    int threadIndex;
};
      

int isExecuted = 0;
int returnValue = 0; /* not used; need something to keep compiler happy */
pthread_mutex_t mut = PTHREAD_MUTEX_INITIALIZER; /* the lock used for processing */

/* this is only necessary for proper termination of threads - you should not need to access this part in your code */
struct threadInfo_t {
    pthread_t pthreadInfo;
    pthread_attr_t attributes;
    int status;
};
struct threadInfo_t *serverThreads = NULL;
int noOfThreads = 0;
pthread_rwlock_t threadLock =  PTHREAD_RWLOCK_INITIALIZER;
pthread_cond_t threadCond = PTHREAD_COND_INITIALIZER;
pthread_mutex_t threadEndLock = PTHREAD_MUTEX_INITIALIZER;

// Linked List
struct Query {
    char* ip;
    int port;
    struct Query* next;
};

struct Rule {
    char* ipStart;
    char* ipEnd;
    int portStart;
    int portEnd;
    struct Query* queries;
    struct Rule* next;
};

struct Rule* head = NULL;

/*struct Query* createQuery(char* ip, int port) {
    struct Query* query = (struct Query*) malloc(sizeof(struct Query));
    query->ip = ip;
    query->port = port;
    query->next = NULL;
    return query;
}*/

struct Query* createQuery(char* ip, int port) {
    struct Query* query = (struct Query*) malloc(sizeof(struct Query));
    query->ip = (char*) malloc(strlen(ip) + 1);
    strcpy(query->ip, ip);
    query->port = port;
    query->next = NULL;
    return query;
}

/*void addQuery(struct Rule* rule, struct Query* query) {
    if (rule->queries == NULL) {
        rule->queries = query;
    } else {
        struct Query* curr = rule->queries;
        while (curr->next != NULL) {
            curr = curr->next;
        }
        curr->next = query;
    }
}*/
void addQuery(struct Rule* rule, char* ip, int port) {
    struct Query* query = createQuery(ip, port);
    if (rule->queries == NULL) {
        rule->queries = query;
    } else {
        struct Query* curr = rule->queries;
        while (curr->next != NULL) {
            curr = curr->next;
        }
        curr->next = query;
    }
}

/* helper function to parse an IP address */
int parseIP(char* str, char** ipStart, char** ipEnd) {
    int len = strlen(str);
    int i;
    for (i = 0; i < len; i++) {
        if (str[i] == '-') {
            str[i] = '\0';
            *ipStart = str;
            *ipEnd = str + i + 1;
            return 1;
        } else if (!isdigit(str[i]) && str[i] != '.') {
            return 0;
        }
    }
    *ipStart = str;
    *ipEnd = str;
    return 1;
}

/* helper function to parse a port number */
int parsePort(char* str, int* portStart, int* portEnd) {
    int len = strlen(str);
    int i;
    for (i = 0; i < len; i++) {
        if (str[i] == '-') {
            str[i] = '\0';
            *portStart = atoi(str);
            *portEnd = atoi(str + i + 1);
            return 1;
        } else if (!isdigit(str[i])) {
            return 0;
        }
    }
    *portStart = atoi(str);
    *portEnd = atoi(str);
    return 1;
}

/* helper function to print a rule */
void printRule(struct Rule* rule) {
    printf("%s-%s %d-%d\n", rule->ipStart, rule->ipEnd, rule->portStart, rule->portEnd);
}

/* helper function to free a rule */
void freeRule(struct Rule* rule) {
    free(rule->ipStart);
    free(rule->ipEnd);
    free(rule);
}

/* helper function to add a rule to the linked list */
void addRule(struct Rule** head, char* ipStart, char* ipEnd, int portStart, int portEnd) {
    struct Rule* newRule = malloc(sizeof(struct Rule));
    newRule->ipStart = strdup(ipStart);
    newRule->ipEnd = strdup(ipEnd);
    newRule->portStart = portStart;
    newRule->portEnd = portEnd;
    newRule->next = *head;
    *head = newRule;
}

/* helper function to delete a rule from the linked list */
int deleteRule(struct Rule** headRef, char* ipStart, char* ipEnd, int portStart, int portEnd) {
    struct Rule* current = *headRef;
    struct Rule* prev = NULL;
    while (current != NULL) {
        if (strcmp(current->ipStart, ipStart) == 0 && strcmp(current->ipEnd, ipEnd) == 0 &&
            current->portStart == portStart && current->portEnd == portEnd) {
            if (prev == NULL) {
                *headRef = current->next;
            } else {
                prev->next = current->next;
            }
            free(current->ipStart);
            free(current->ipEnd);
            free(current);
            return 1;
        }
        prev = current;
        current = current->next;
    }
    return 0;
}

/* helper function to check if an IP address and port number are allowed */
int checkRule(struct Rule* head, char* ipStart, char* ipEnd, int portStart, int portEnd) {
    struct Rule* current = head;
    while (current != NULL) {
        if (strcmp(current->ipStart, ipStart) <= 0 && strcmp(current->ipEnd, ipEnd) >= 0 &&
            current->portStart <= portStart && current->portEnd >= portEnd) {
            addQuery(current, ipStart, portStart);
            return 1;
        }
        current = current->next;
    }
    return 0;
}

/* helper function to parse a rule and add it to the linked list */
int parseRule(struct Rule** head, char* str) {
    char* ipStart;
    char* ipEnd;
    int portStart;
    int portEnd;
    char* token = strtok(str, " ");
    if (!parseIP(token, &ipStart, &ipEnd)) {
        return 0;
    }
    token = strtok(NULL, " ");
    if (!parsePort(token, &portStart, &portEnd)) {
        return 0;
    }
    addRule(head, ipStart, ipEnd, portStart, portEnd);
    return 1;
}

/* helper function to print the linked list */
void printList(struct Rule* head) {
    struct Rule* current = head;
    while (current != NULL) {
        printRule(current);
        current = current->next;
    }
}

/* helper function to free the linked list */
void freeList(struct Rule* head) {
    struct Rule* current = head;
    while (current != NULL) {
        struct Rule* next = current->next;
        freeRule(current);
        current = next;
    }
}

void add_rule(char* ip, char* port, char* response) {
    char* ipStart;
    char* ipEnd;
    int portStart;
    int portEnd;
    if (!parseIP(ip, &ipStart, &ipEnd) || !parsePort(port, &portStart, &portEnd)) {
        sprintf(response, "Invalid rule: %s %s", ip, port);
        return;
    }
    addRule(&head, ipStart, ipEnd, portStart, portEnd);
    sprintf(response, "Rule added");
}

void delete_rule(char* ip, char* port, char* response) {
    char* ipStart;
    char* ipEnd;
    int portStart;
    int portEnd;
    if (!parseIP(ip, &ipStart, &ipEnd) || !parsePort(port, &portStart, &portEnd)) {
        sprintf(response, "Invalid rule: %s %s", ip, port);
        return;
    }
    if (deleteRule(&head, ipStart, ipEnd, portStart, portEnd)) {
        sprintf(response, "Deleted rule for IP %s and port %s", ip, port);
    } else {
        sprintf(response, "Rule not found for IP %s and port %s", ip, port);
    }
}

void check_ip_port(char* ip, char* port, char* response) {
    char* ipStart;
    char* ipEnd;
    int portStart;
    int portEnd;
    if (!parseIP(ip, &ipStart, &ipEnd) || !parsePort(port, &portStart, &portEnd)) {
        sprintf(response, "Invalid IP address or port: %s %s", ip, port);
        return;
    }
    if (checkRule(head, ipStart, ipEnd, portStart, portEnd)) {
        sprintf(response, "Connection accepted");
    } else {
        sprintf(response, "Connection rejected");
    }
}

        //addMatchedQuery(rules[ruleIndex], ipStart, ipEnd, portStart, portEnd);

/*void check_ip_port(char* ip, char* port, char* response) {
    char* ipStart;
    char* ipEnd;
    int portStart;
    int portEnd;
    if (!parseIP(ip, &ipStart, &ipEnd) || !parsePort(port, &portStart, &portEnd)) {
        sprintf(response, "Invalid IP address or port: %s %s", ip, port);
        return;
    }
    struct Rule* rule = findRule(head, ipStart, ipEnd, portStart, portEnd);
    if (rule) {
        if (checkRule(head, ipStart, ipEnd, portStart, portEnd)) {
            sprintf(response, "Connection accepted");
            //struct Query* query = createQuery(ip, port);
            //addQuery(rule, query);
            addQuery(rule, ip, port);
        } else {
            sprintf(response, "Connection rejected");
        }
    } else {
        sprintf(response, "No rule found for IP address and port");
    }
}*/

void listRules(struct Rule* head, char* response) {
    if (head == NULL) {
        sprintf(response, "No rules found");
        return;
    }
    char ruleStr[MAX_IP_LENGTH + MAX_PORT_LENGTH + 10];
    sprintf(response, "Current firewall rules:\n");
    struct Rule* current = head;
    while (current != NULL) {
        sprintf(ruleStr, "%s-%s:%d-%d\n", current->ipStart, current->ipEnd, current->portStart, current->portEnd);
        strcat(response, ruleStr);
        current = current->next;
    }
}

/*void list_rules(char* response) {
    if (head == NULL) {
        sprintf(response, "No rules found");
        return;
    }
    char rule_str[MAX_IP_LENGTH + MAX_PORT_LENGTH + 10];
    //sprintf(response, "Current firewall rules:\n");
    struct Rule* current = head;
    while (current != NULL) {
        sprintf(rule_str, "%s-%s:%d-%d\n", current->ipStart, current->ipEnd, current->portStart, current->portEnd);
        strcat(response, rule_str);
        current = current->next;
    }
}*/

/*void list_rules(char* response) {
    if (head == NULL) {
        sprintf(response, "No rules found");
        return;
    }
    char rule_str[MAX_IP_LENGTH + MAX_PORT_LENGTH + 10];
    struct Rule* current = head;
    while (current != NULL) {
        sprintf(rule_str, "Rule: %s-%s:%d-%d\n", current->ipStart, current->ipEnd, current->portStart, current->portEnd);
        strcat(response, rule_str);
        struct Query* current_query = current->queries;
        while (current_query != NULL) {
            sprintf(rule_str, "Query: %s %d\n", current_query->ip, current_query->port);
            strcat(response, rule_str);
            current_query = current_query->next;
        }
        current = current->next;
    }
}*/

/*void list_rules(char** response) {
    if (head == NULL) {
        *response = malloc(strlen("No rules found") + 1);
        strcpy(*response, "No rules found");
        return;
    }
    char rule_str[MAX_IP_LENGTH + MAX_PORT_LENGTH + 10];
    size_t response_size = 0;
    struct Rule* current = head;
    while (current != NULL) {
        sprintf(rule_str, "Rule: %s-%s:%d-%d\n", current->ipStart, current->ipEnd, current->portStart, current->portEnd);
        response_size += strlen(rule_str);
        *response = realloc(*response, response_size + 1);
        strcat(*response, rule_str);
        struct Query* current_query = current->queries;
        while (current_query != NULL) {
            sprintf(rule_str, "Query: %s %d\n", current_query->ip, current_query->port);
            response_size += strlen(rule_str);
            *response = realloc(*response, response_size + 1);
            strcat(*response, rule_str);
            current_query = current_query->next;
        }
        current = current->next;
    }
}*/

/*void list_rules(char* response) {
    if (head == NULL) {
        strcpy(response, "No rules found");
        return;
    }
    char rule_str[MAX_IP_LENGTH + MAX_PORT_LENGTH + 10];
    size_t response_size = 0;
    struct Rule* current = head;
    while (current != NULL) {
        sprintf(rule_str, "Rule: %s-%s %d-%d\n", current->ipStart, current->ipEnd, current->portStart, current->portEnd);
        response_size += strlen(rule_str);
        strcat(response, rule_str);
        struct Query* current_query = current->queries;
        while (current_query != NULL) {
            sprintf(rule_str, "Query: %s %d\n", current_query->ip, current_query->port);
            response_size += strlen(rule_str);
            strcat(response, rule_str);
            current_query = current_query->next;
        }
        current = current->next;
    }
}*/

void list_rules(char* response) {
    if (head == NULL) {
        strcpy(response, "No rules found");
        return;
    }
    char rule_str[MAX_IP_LENGTH + MAX_PORT_LENGTH + 10];
    size_t response_size = 0;
    struct Rule* current = head;
    while (current != NULL) {
        sprintf(rule_str, "Rule: %s-%s:%d-%d\n", current->ipStart, current->ipEnd, current->portStart, current->portEnd);
        response_size += strlen(rule_str);
        strcat(response, rule_str);
        struct Query* current_query = current->queries;
        while (current_query != NULL) {
            sprintf(rule_str, "Query: %s %d\n", current_query->ip, current_query->port);
            response_size += strlen(rule_str);
            strcat(response, rule_str);
            current_query = current_query->next;
        }
        current = current->next;
    }
}

/* For each connection, this function is called in a separate thread. You need to modify this function. */
void *processRequest (void *arg) {
    struct threadArgs_t *threadArgs;
    char buffer[BUFFERLENGTH];
    int n;
    int tmp;

    threadArgs = (struct threadArgs_t *) arg;
    bzero (buffer, BUFFERLENGTH);
    n = read (threadArgs->newsockfd, buffer, BUFFERLENGTH -1);
    if (n < 0) 
        error ("ERROR reading from socket");

    printf ("Here is the message: %s\n",buffer);
    char command = buffer[0];
    char* args_str = buffer + 2;
    printf ("Here is the command: %c\n",command);
    printf ("Here is the rest: %s\n",args_str);
    char* response = malloc(BUFFERLENGTH * sizeof(char));
    switch(command) {
        case 'A': {
            // Add rule
            char* ip = strtok(args_str, " ");
            char* port = strtok(NULL, " ");
            // TODO: Implement adding rule
            //addRule(args_str, response);
            add_rule(ip, port, response);
            //sprintf(response, "Added rule for IP %s and port %s", ip, port);
            break;
        }
        case 'C': {
            // Check IP address and port
            char* ip = strtok(args_str, " ");
            char* port = strtok(NULL, " ");
            // TODO: Implement checking IP address and port
            check_ip_port(ip, port, response);
            //sprintf(response, "Checked IP %s and port %s", ip, port);
            break;
        }
        case 'D': {
            // Delete rule
            char* ip = strtok(args_str, " ");
            char* port = strtok(NULL, " ");
            // TODO: Implement deleting rule
            //delete_rule(args_str, response);
            delete_rule(ip, port, response);
            //sprintf(response, "Deleted rule for IP %s and port %s", ip, port);
            break;
        }
        case 'L': {
            // Show current firewall rules
            // TODO: Implement showing current firewall rules
            list_rules(response);
            //sprintf(response, "Current firewall rules");
            break;
        }
        default: {
            sprintf(response, "Illegal Request");
            break;
        }
    }
    pthread_mutex_lock (&mut); /* lock exclusive access to variable isExecuted */
    tmp = isExecuted;

    isExecuted = tmp +1;
    pthread_mutex_unlock (&mut); /* release the lock */
    n = write (threadArgs->newsockfd, response, BUFFERLENGTH);
    if (n < 0) 
        error ("ERROR writing to socket");
       
    /* these two lines are required for proper thread termination */
    serverThreads[threadArgs->threadIndex].status = THREAD_FINISHED;
    pthread_cond_signal(&threadCond);
  
    close (threadArgs->newsockfd); /* important to avoid memory leak */  
    free (threadArgs);
    free(response);
    pthread_exit (&returnValue);
}

/* finds unused thread info slot; allocates more slots if necessary
   only called by main thread */
int findThreadIndex () {
    int i, tmp;

    for (i = 0; i < noOfThreads; i++) {
	if (serverThreads[i].status == THREAD_AVAILABLE) {
	    serverThreads[i].status = THREAD_IN_USE;
	    return i;
	}
    }

    /* no available thread found; need to allocate more threads */
    pthread_rwlock_wrlock (&threadLock);
    serverThreads = realloc(serverThreads, ((noOfThreads + THREADS_ALLOCATED) * sizeof(struct threadInfo_t)));
    noOfThreads = noOfThreads + THREADS_ALLOCATED;
    pthread_rwlock_unlock (&threadLock);
    if (serverThreads == NULL) {
    	fprintf (stderr, "Memory allocation failed\n");
	exit (1);
    }
    /* initialise thread status */
    for (tmp = i+1; tmp < noOfThreads; tmp++) {
	serverThreads[tmp].status = THREAD_AVAILABLE;
    }
    serverThreads[i].status = THREAD_IN_USE;
    return i;
}

/* waits for threads to finish and releases resources used by the thread management functions. You don't need to modify this function */
void *waitForThreads(void *args) {
    int i, res;
    while (1) {
	pthread_mutex_lock(&threadEndLock);
	pthread_cond_wait(&threadCond, &threadEndLock);
	pthread_mutex_unlock(&threadEndLock);

	pthread_rwlock_rdlock(&threadLock);
	for (i = 0; i < noOfThreads; i++) {
	    if (serverThreads[i].status == THREAD_FINISHED) {
		res = pthread_join (serverThreads[i].pthreadInfo, NULL);
		if (res != 0) {
		    fprintf (stderr, "thread joining failed, exiting\n");
		    exit (1);
		}
		serverThreads[i].status = THREAD_AVAILABLE;
	    }
	}
	pthread_rwlock_unlock(&threadLock);
    }
}

int main(int argc, char *argv[])
{
    socklen_t clilen;
    int sockfd, portno;
    struct sockaddr_in6 serv_addr, cli_addr;
    int result;
    pthread_t waitInfo;
    pthread_attr_t waitAttributes;

    if (argc < 2) {
        fprintf (stderr,"ERROR, no port provided\n");
        exit(1);
    }
     
    /* create socket */
    sockfd = socket (AF_INET6, SOCK_STREAM, 0);
    if (sockfd < 0) 
        error("ERROR opening socket");
    bzero ((char *) &serv_addr, sizeof(serv_addr));
    portno = atoi(argv[1]);
    serv_addr.sin6_family = AF_INET6;
    serv_addr.sin6_addr = in6addr_any;
    serv_addr.sin6_port = htons (portno);

    /* bind it */
    if (bind(sockfd, (struct sockaddr *) &serv_addr, sizeof(serv_addr)) < 0) 
        error("ERROR on binding");

    /* ready to accept connections */
    listen (sockfd,5);
    clilen = sizeof (cli_addr);
     
    /* create separate thread for waiting  for other threads to finish */
    if (pthread_attr_init (&waitAttributes)) {
	    fprintf (stderr, "Creating initial thread attributes failed!\n");
	    exit (1);
    }

    result = pthread_create (&waitInfo, &waitAttributes, waitForThreads, NULL);
    if (result != 0) {
	    fprintf (stderr, "Initial Thread creation failed!\n");
	    exit (1);
    }


    /* now wait in an endless loop for connections and process them */
    while(1) {
       
	    struct threadArgs_t *threadArgs; /* must be allocated on the heap to prevent variable going out of scope */
	    int threadIndex;

        threadArgs = malloc(sizeof(struct threadArgs_t));
        if (!threadArgs) {
	        fprintf (stderr, "Memory allocation failed!\n");
	        exit (1);
        }

        /* waiting for connections */
        threadArgs->newsockfd = accept( sockfd, (struct sockaddr *) &cli_addr, &clilen);
        if (threadArgs->newsockfd < 0) 
	        error ("ERROR on accept");

        /* create thread for processing of connection */
        threadIndex =findThreadIndex();
        threadArgs->threadIndex = threadIndex;
        if (pthread_attr_init (&(serverThreads[threadIndex].attributes))) {
	        fprintf (stderr, "Creating thread attributes failed!\n");
	        exit (1);
        }
       
       
        result = pthread_create (&(serverThreads[threadIndex].pthreadInfo), &(serverThreads[threadIndex].attributes), processRequest, (void *) threadArgs);
        if (result != 0) {
	        fprintf (stderr, "Thread creation failed!\n");
	        exit (1);
        }
    }
}