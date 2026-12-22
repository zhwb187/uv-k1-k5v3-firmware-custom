#ifndef APPS_CWCONTACT_PROFILE_H
#define APPS_CWCONTACT_PROFILE_H

/* Mutable CW Contact asset block (the CW message).  CW Edit owns the editor; CW Contact only
 * reads this fixed layout.  Reconstructed from the installed CWContact.app / CWEdit.app
 * (marker "CWC1", 72 bytes, 64-character message): the original header was not in the tree. */
#define CWC_PROFILE_MAGIC        0x31435743u /* "CWC1" */
#define CWC_PROFILE_LEN          72u
#define CWC_MSG_MAX              64u

#define CWC_PROFILE_MSG_LEN      4u   /* message length in characters */
#define CWC_PROFILE_MSG          8u   /* the message, padded with spaces to CWC_MSG_MAX */

/* Hand-off protocol: CW Contact asks the editor to return after saving. */
#define CWC_CONTACT_APP_NAME     "CW Contact"
#define CWC_EDIT_APP_NAME        "CW Edit"
#define CWC_HANDOFF_EDIT_RETURN  1u

_Static_assert(CWC_PROFILE_MSG + CWC_MSG_MAX == CWC_PROFILE_LEN,
               "CW profile layout must match its declared length");

#endif
