/* PC byte-stream driver for the real C client. No motors, no STM32 HAL.
 * stdin: BOOT | BEGIN job | SCAN job oid | DONE job oid box ok |
 *        SHOWN job oid | ABORT | REBOOT | TICK absolute_ms | RX @V1,...*CRC
 * stdout: TX <wire>, EV <type> <error> <job> <oid> <status> <total>, RET, END.
 */
#include "vision_client.h"
#include <stdio.h>
#include <string.h>
static vision_client_t client;
static uint32_t now;
static int transmit(const uint8_t *bytes,uint16_t len,void *user)
{
    (void)user;
    printf("TX %.*s",(int)len,(const char *)bytes);
    fflush(stdout);
    return 0;
}
int main(void)
{
    static const comm_io_t io={transmit,NULL};
    char line[512],cmd[16];
    unsigned j,o,b,k,t;
    vision_client_init(&client,&io,NULL);
    while(fgets(line,sizeof(line),stdin)) {
        int ret=-1;
        if(sscanf(line,"%15s",cmd)!=1) continue;
        if(!strcmp(cmd,"RX")) {
            size_t n=strlen(line+3);
            vision_feed(&client,(const uint8_t *)line+3,(uint16_t)(n/2u),now);
            vision_feed(&client,(const uint8_t *)line+3+n/2u,(uint16_t)(n-n/2u),now);
            ret=1;
        } else if(!strcmp(cmd,"BOOT")) ret=vision_boot(&client,now);
        else if(!strcmp(cmd,"REBOOT")) {
            vision_client_init(&client,&io,NULL); /* New MCU, same camera process. */
            ret=vision_boot(&client,now);
        }
        else if(sscanf(line,"BEGIN %u",&j)==1) ret=vision_begin(&client,(uint16_t)j,now);
        else if(sscanf(line,"SCAN %u %u",&j,&o)==2)
            ret=vision_scan(&client,(uint16_t)j,(uint16_t)o,now+13000u,now);
        else if(sscanf(line,"DONE %u %u %u %u",&j,&o,&b,&k)==4)
            ret=vision_done(&client,(uint16_t)j,(uint16_t)o,(uint8_t)b,(int)k,now);
        else if(sscanf(line,"SHOWN %u %u",&j,&o)==2)
            ret=vision_shown(&client,(uint16_t)j,(uint16_t)o,now);
        else if(!strcmp(cmd,"ABORT")) ret=vision_abort(&client,now);
        else if(sscanf(line,"TICK %u",&t)==1) {now=t;ret=1;}
        vision_event_t e;
        while(vision_poll(&client,now,&e))
            printf("EV %u %u %u %u %u %u\n",(unsigned)e.type,(unsigned)e.error,
                (unsigned)e.job,(unsigned)e.oid,
                (unsigned)e.result.status,(unsigned)e.display.total);
        printf("RET %d\nEND\n",ret); fflush(stdout);
    }
    return 0;
}
