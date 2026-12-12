/* Firmware-only adapter for EFI_PCI_IO_PROTOCOL. Exclusive open triggers
 * driver stop under the UEFI driver model; held until ExitBootServices. */
typedef struct EFI_PCI_IO EFI_PCI_IO;
typedef S (EFIAPI *PCI_MEM_RW)(EFI_PCI_IO*,unsigned,unsigned char,U,U,P);
struct EFI_PCI_IO {
 P poll_mem,poll_io;
 PCI_MEM_RW mem_read,mem_write;
 P io_read,io_write,pci_read,pci_write,copy_mem,map,unmap,alloc,free,flush;
 S (EFIAPI *location)(EFI_PCI_IO*,U*,U*,U*,U*);
};
_Static_assert(__builtin_offsetof(EFI_PCI_IO,location)==112,"PCI IO location ABI");
static GUID pci_io_guid={0x4cf5b200,0x68b8,0x4ca5,{0x9e,0xec,0xb2,0x3e,0x3f,0x50,0x02,0x9a}};
struct uefi_nic_io {BS *bs;EFI_PCI_IO *pci;struct pci_control *control;struct fw_nic_handoff *h;};
static int uefi_nic_read(void *v,unsigned reg,unsigned *out){
 struct uefi_nic_io *a=v;
 struct pci_nic n=a->control->nic;
 if(!pci_runtime_mapping(a->control)||(hal_pci_read(0,n.bus,n.dev,n.fn,4)&7)!=2)return 0;
 a->h->status=a->pci->mem_read(a->pci,2,0,reg,1,out);return !a->h->status;
}
static int uefi_nic_write(void *v,unsigned reg,unsigned value){
 struct uefi_nic_io *a=v;struct pci_nic n=a->control->nic;
 if(!pci_runtime_mapping(a->control)||(hal_pci_read(0,n.bus,n.dev,n.fn,4)&7)!=2)return 0;
 a->h->status=a->pci->mem_write(a->pci,2,0,reg,1,&value);return !a->h->status;
}
static int uefi_nic_stall(void *v,unsigned us){struct uefi_nic_io *a=v;a->h->status=a->bs->stall(us);return !a->h->status;}
static int uefi_nic_location(EFI_PCI_IO *io,struct pci_nic n){
 U seg,b,d,f;return io&&io->location&&!io->location(io,&seg,&b,&d,&f)&&!seg&&b==n.bus&&d==n.dev&&f==n.fn;
}
static void uefi_nic_handoff(BS *bs,P image,struct fw_nic_handoff *h){
 struct pci_control p={.read=hal_pci_read,.write16=hal_pci_write16};
 P *handles=0,match=0;U count=0;unsigned matches=0;
 h->stage=FW_NIC_DISCOVERY;
 if(!pci_nic_scan(hal_pci_read,0,&p.nic))goto done;
 struct pci_nic n=p.nic;
 field("[fw-net] PCI BDF: ",pci_bdf(n));field("[fw-net] device: ",n.device);field("[fw-net] BAR0: ",n.bar);
 field("[fw-net] initial command: ",hal_pci_read(0,n.bus,n.dev,n.fn,4)&65535U);
 h->status=bs->locate(2,&pci_io_guid,0,&count,&handles);
 if(h->status)goto done;
 for(U i=0;i<count;i++){
  EFI_PCI_IO *io=0;
  if(!bs->handle(handles[i],&pci_io_guid,(P*)&io)&&uefi_nic_location(io,n)){match=handles[i];matches++;}
 }
 h->status=bs->freepool(handles);if(h->status||matches!=1)goto done;
 h->stage=FW_NIC_CLAIM;
 h->status=bs->disconnect(match,0,0);field("[fw-net] disconnect status: ",h->status);
 /* OVMF may report NOT_FOUND when no driver is disconnected. This is
  * NOT ownership: only a successful exclusive open below admits writes. */
 if(!fw_nic_disconnect_allows_claim(h->status))goto done;
 EFI_PCI_IO *io=0;
 h->status=bs->open_protocol(match,&pci_io_guid,(P*)&io,image,0,0x20);
 field("[fw-net] exclusive status: ",h->status);
 if(h->status||!uefi_nic_location(io,n)||!io->mem_read||!io->mem_write||!pci_handoff_identity(&p))goto done;
 /* Exclusive ownership remains held even on failure; do not reconnect a
  * partially reset controller. No EFI call is made after the final map. */
 struct uefi_nic_io ctx={bs,io,&p,h};
 (void)fw_nic_prepare(&p,hal_pci_write32,(struct fw_nic_io){&ctx,uefi_nic_read,uefi_nic_write,uefi_nic_stall},h);
 done:
 field("[fw-net] stage: ",h->stage);field("[fw-net] status: ",h->status);
 field("[fw-net] command before reset: ",h->command_before);field("[fw-net] command after: ",h->command_after);
 field("[fw-net] reset CTRL: ",h->reset_ctrl);field("[fw-net] aperture bytes: ",h->size);
}
